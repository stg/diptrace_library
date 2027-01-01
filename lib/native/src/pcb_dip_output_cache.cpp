#include "pcb_dip_encoder.hpp"
#include "pcb_cached_group.hpp"
#include "xml_catalog_output.hpp"

#include <diptrace/detail/catalogue_codec.hpp>
#include <algorithm>

namespace diptrace::detail {
namespace {
Record child(const Record& owner, std::string_view kind) {
    return owner.valid() && owner.child_count(kind) ? owner.child(kind) : Record{};
}

std::size_t owned_rows(const Record& owner, std::string_view kind, std::string_view item) {
    const auto rows = child(owner, kind);
    return rows.valid() ? rows.child_count(item) : 0;
}

} // namespace

PcbCachePadLayout::PcbCachePadLayout(const Record& pattern, std::span<const Record> definitions)
    : pad_count_(owned_rows(pattern, "Pads", "Pad")) {
    if (!pad_count_) return;
    std::vector<std::int64_t> unavailable;
    for (const auto& definition : definitions) {
        const auto part = child(definition, "Part");
        if (!part.valid() || optional_integer(part, "PartType", 0) != 0) continue;
        for (const auto& pin : pcb_children(part, "Pins", "Pin")) {
            if (!optional_boolean(pin, "Enabled", true) || !std::holds_alternative<UnresolvedReference>(pin.get("Pad"))) continue;
            if (const auto key = pin.integer("Number"); key > 0) unavailable.push_back(key);
        }
    }
    std::ranges::sort(unavailable);
    unavailable.erase(std::unique(unavailable.begin(), unavailable.end()), unavailable.end());
    for (const auto saved : unavailable) {
        if (static_cast<std::uint64_t>(saved) > pad_count_ + gaps_.size()) break;
        gaps_.push_back({saved, saved - static_cast<std::int64_t>(gaps_.size()) - 1});
    }
}

std::int64_t PcbCachePadLayout::key(std::int64_t current) const {
    if (current <= 0 || static_cast<std::uint64_t>(current) > pad_count_)
        throw ReferenceError("cached pad assignment is outside its physical domain");
    const auto next = std::ranges::upper_bound(gaps_, current - 1, {}, &Gap::preceding_pads);
    return current + (next - gaps_.begin());
}

bool PcbCachePadLayout::occupied(std::int64_t saved) const {
    return saved > 0 && static_cast<std::uint64_t>(saved) <= pad_count_ + gaps_.size()
        && !std::ranges::binary_search(gaps_, saved, {}, &Gap::saved);
}

void DipEncoder::named_text_rows(const Record& owner, std::string_view collection, std::string_view kind,
                                 std::string_view field) {
    const auto rows = pcb_children(owner, collection, kind);
    count(rows.size());
    for (const auto& row : rows) texts(row, {field});
}

void DipEncoder::classification(const Record& record, std::string_view prefix) {
    const std::string name{prefix};
    texts(record, {name + "_CategoryName"});
    integers(record, {name + "_CategoryIndex"}, -1);
    const auto types = pcb_children(record, name + "_CategoryTypes", "CategoryType");
    count(types.size());
    for (const auto& type : types) {
        texts(type, {"Type", "SubType"});
        integers(type, {"TypeIndex", "SubTypeIndex"}, -1);
    }
}

void DipEncoder::possible_names(const Record& pattern) {
    named_text_rows(pattern, "PossibleNames", "PossibleName", "Name");
}

void DipEncoder::user_fields(const Record& record) {
    const auto fields = pcb_children(record, "UserFields", "UserField");
    count(fields.size());
    for (const auto& field : fields) {
        texts(field, {"Name", "Value"});
        integers(field, {"Type"});
    }
}

void DipEncoder::placement_metadata() {
    for (const auto& placed : placements()) integers(child(placed.pattern, "Model3D"), {"Units"});
    for (const auto& pour : pcb_children(board_, "CopperPours", "CopperPour")) integers(pour, {"RatlineMode"});
    for (const auto& placed : placements()) {
        integers(placed.pattern, {"Mounting"}, -1);
        texts(placed.component, {"Datasheet", "Manufacturer"});
        classification(placed.pattern, "Pattern");
        classification(placed.component, "Component");
        possible_names(placed.pattern);
    }
}

std::vector<Record> pcb_cache_definitions_for_output(const Record& slot, const ExportNotices& notices) {
    auto definitions = slot.children("Definition");
    if (const auto selected = slot.target("PinDefinition")) {
        const auto first = std::ranges::find(definitions, *selected);
        if (first == definitions.end()) throw ReferenceError("PCB pin-assignment definition belongs to another cache slot");
        if (!owned_rows(child(*first, "Pattern"), "Pads", "Pad"))
            throw ReferenceError("PCB pin-assignment definition requires a physical pad domain");
        if (first != definitions.begin()) {
            std::rotate(definitions.begin(), first, first + 1);
            notices.add("cached-footprint-order", "Saved the pin-assignment definition first in its slot.", slot,
                "Definitions and pin assignments retain their identities.", Severity::info);
        }
    }
    return definitions;
}

const std::vector<PcbCacheSlotOutput>& DipEncoder::cache_slots() {
    if (!cache_slots_.empty()) return cache_slots_;
    const auto cache = child(board_, "CacheLib");
    const auto slots = pcb_children(cache, "Slots", "Slot");
    cache_slots_.reserve(slots.size());
    for (const auto& slot : slots) {
        auto definitions = pcb_cache_definitions_for_output(slot, notices_);
        const auto primary = definitions.empty() ? Record{} : child(definitions.front(), "Pattern");
        PcbCachePadLayout pads(primary, definitions);
        cache_slots_.push_back({slot, std::move(definitions), std::move(pads)});
    }
    return cache_slots_;
}

void DipEncoder::library_cache() {
    texts(board_, {"ProjectLibs_Name"});
    integers(board_, {"ProjectLibs_Type", "ProjectLibs_Content"});
    named_text_rows(board_, "ProjectLibs_Folders", "Folder", "Path");
    named_text_rows(board_, "ProjectLibs_Libs", "Lib", "Path");
    flags(board_, {"ProjectLibs_Sorted"});
    const auto links = pcb_children(board_, "DesignCache_Links", "Link");
    const auto& slots = cache_slots();
    integer(static_cast<std::int64_t>(links.size()) - 1);
    count(links.size());
    for (const auto& link : links) {
        const auto key = link.integer("SlotIndex");
        if (std::holds_alternative<UnresolvedReference>(link.get("Slot"))) {
            if (key >= 0 && static_cast<std::uint64_t>(key) < slots.size())
                throw ReferenceError("DIP would resolve an unavailable cache link to a different slot");
            notices_.add("unresolved-design-cache-slot", "Retained the unavailable library slot index.", link,
                "Assign a current slot to repair the link.");
        }
        integer(key);
    }

    const auto cache = child(board_, "CacheLib");
    const auto categories = child(cache, "Categories");
    if (categories.valid()) write_categories(out_, categories); else count(0);
    named_text_rows(cache, "Subfolders", "Folder", "Name");
    if (options_.diagnostics.report && cache.valid()) {
        for (const auto name : {"Patterns", "PadStyles"}) {
            const auto collection = child(cache, name);
            if (collection.valid() && collection.child_count())
                notices_.add("independent-library-definitions", "DIP omits independent library catalogue entries.", collection,
                    "Placed and cached definitions are retained.");
        }
        const auto catalogue = child(cache, "PatternCategories");
        if (catalogue.valid() && catalogue.child_count("Category")) {
            std::vector<Record> patterns;
            for (const auto& slot : slots)
                for (const auto& definition : slot.definitions)
                    if (const auto pattern = child(definition, "Pattern"); pattern.valid()) patterns.push_back(pattern);
            for (const auto& placed : placements())
                if (placed.pattern.valid()) patterns.push_back(placed.pattern);
            if (reconstructs_pattern_catalogue(catalogue, patterns))
                notices_.add("reconstructed-pattern-catalogue", "The pattern catalogue can be rebuilt from footprint classifications.",
                    catalogue, "The category names, keys and order are retained.", Severity::info);
            else notices_.add("independent-library-definitions", "DIP omits independent library catalogue entries.", catalogue,
                "Placed and cached definitions retain their classifications.");
        }
    }
    count(slots.size());
    for (const auto& slot : slots) {
        count(slot.definitions.size());
        if (slot.definitions.empty()) continue;
        const auto pin_pattern = child(slot.definitions.front(), "Pattern");
        for (const auto& definition : slot.definitions) {
            const PcbCachePadLayout own(child(definition, "Pattern"));
            cached_definition(definition, pin_pattern, slot.pads, definition == slot.definitions.front() ? slot.pads : own);
        }
    }
    for (const auto& slot : slots) texts(slot.slot, {"LibPath"});
}

void DipEncoder::cached_parameters(const Record& pattern) {
    integers(pattern, {"Type"});
    flags(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
    integers(pattern, {"Number1", "Number2"});
    numbers(pattern, {"Spacing1", "Spacing2"});
    flags(pattern, {"VariableParameter5"});
    numbers(pattern, {"Spacing3"});
    flags(pattern, {"LockProperties"});
    if (pattern.valid() && pattern.has("PatternOrientation")) integral_number(pattern, "PatternOrientation"); else integer(0);
    numbers(pattern, {"Width", "Height", "PadWidth", "PadHeight"});
    integers(pattern, {"PadShape"});
    flags(pattern, {"SurfacePad"});
    numbers(pattern, {"PadHole", "PadHoleH"});
    integers(pattern, {"PadHoleType"});
    texts(pattern, {"Name"});
    numbers(pattern, {"OriginX", "OriginY"});
}

void DipEncoder::cached_footprint(const Record& pattern, const PcbCachePadLayout& pads) {
    count(pads.saved_size());
    pads.visit(pattern, [&](const Record& pad, std::size_t key) {
        const bool active = pad.valid();
        out_.boolean(active && dip_output_quarters(pad.number("PadAngle")) % 2 == 1);
        integer(active ? static_cast<std::int64_t>(key) : -1);
        numbers(pad, {"X", "Y"});
        texts(pad, {"StringNumber", "Name"});
        pad_geometry(pad);
        flags(pad, {"Locked", "Sided"});
        pad_mask_states(pad, false);
        numbers(pad, {"CustomSwell_New", "CustomShrink_New"}, -1000.);
        if (active && pad.has("Id"))
            notices_.add("cached-pad-persistent-key", "DIP generates positional cache pad keys.", pad,
                "Pad data and relationships are retained.", Severity::info);
    });
    const geometry::Point size = pattern.valid()
        ? geometry::Point{optional_number(pattern, "Width", 0.), optional_number(pattern, "Height", 0.)} : geometry::Point{};
    count(owned_rows(pattern, "Shapes", "Shape") + 2);
    footprint_slots(pattern, "Shapes", "Shape", [&](const Record& drawing) { footprint_drawing(drawing, size, {}, false); });
    count(owned_rows(pattern, "Holes", "Hole") + 2);
    footprint_slots(pattern, "Holes", "Hole", [&](const Record& hole) { placed_hole(hole, {}); });
    const auto dimensions = pcb_children(pattern, "Dimensions", "Dimension");
    count(dimensions.size());
    for (const auto& dimension : dimensions) {
        flags(dimension, {"Enabled", "Locked"});
        dimension_properties(dimension, {}, false, &pads);
    }
}

void DipEncoder::cached_symbol(const Record& part, const Record& pin_pattern, const PcbCachePadLayout& layout) {
    const auto pins = pcb_children(part, "Pins", "Pin");
    const auto pads = child(pin_pattern, "Pads");
    const auto pad_count = pads.valid() ? pads.child_count("Pad") : 0;
    const auto normal = optional_integer(part, "PartType", 0) == 0;
    count(pins.size());
    for (const auto& pin : pins) {
        const bool enabled = optional_boolean(pin, "Enabled", true);
        out_.boolean(enabled);
        integers(pin, {"Type", "Orientation"});
        const auto selected = pin.get("Pad");
        auto key = pin.integer("Number");
        if (const auto* pad = std::get_if<Record>(&selected)) {
            if (!enabled || !normal || !pads.valid() || pad->parent() != pads)
                throw ReferenceError("DIP cache pin targets a pad outside its active physical domain");
            key = layout.key(key);
        } else if (std::holds_alternative<UnresolvedReference>(selected)) {
            if (!pad_count || !normal || !enabled || layout.occupied(key))
                throw ReferenceError("DIP cannot retain the unavailable cached pin selection in this slot");
            notices_.add("unresolved-cache-pin", "Retained the unavailable pad selection.", pin,
                "Assign a current pad from the slot's physical definition.");
        } else if (normal && enabled && layout.occupied(key)) {
            notices_.add("unresolved-cache-pin", "DIP omits a cached pin number that would select a pad.", pin,
                "The pin remains unassigned.");
            key = -1;
        }
        integer(key);
        numbers(pin, {"X", "Y", "Length"});
        texts(pin, {"Name", "StringNumber"});
        flags(pin, {"ShowName"});
        numbers(pin, {"PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift"});
        integers(pin, {"ElectricType"});
        flags(pin, {"Locked"});
        texts(pin, {"ModelSig"});
        rounded_integer(optional_number(pin, "NameFontSize", 5.));
        numbers(pin, {"NameFontWidth"}, -1.);
        numbers(pin, {"NameFontScale"}, 1.);
        if (pin.has("SignalDelay") && pin.number("SignalDelay") != 0.)
            notices_.add("cached-pin-delay", "DIP omits cached pin signal delay.", pin,
                "Physical pin and pad data are retained.");
    }
    const auto drawings = pcb_children(part, "Shapes", "Shape");
    count(drawings.size());
    for (const auto& drawing : drawings) {
        flags(drawing, {"Enabled"}, true);
        integer(dip_output_quarters(optional_number(drawing, "TextAngle", 0.)));
        integers(drawing, {"Type"});
        rounded_integer(optional_number(drawing, "FontSize", 6.));
        color(drawing, "FontColor");
        integers(drawing, {"FontType"});
        texts(drawing, {"FontName"});
        const auto lines = child(drawing, "TextLine");
        out_.text(lines.valid() && lines.child_count("pt") ? lines.child("pt").text("Text") : std::u16string{});
        numbers(drawing, {"PenWidth"}, .3);
        const auto points = pcb_children(drawing, "Points_New", "pt");
        count(points.size());
        for (const auto& point : points) numbers(point, {"X", "Y"});
        flags(drawing, {"Locked"});
        flags(drawing, {"VectorFont"}, true);
        numbers(drawing, {"FontWidth"}, -1.);
        numbers(drawing, {"FontScale"}, 1.);
        if (optional_boolean(drawing, "ShowPart", false) || optional_boolean(drawing, "MarkingGenerated", false))
            notices_.add("cached-symbol-drawing-options", "DIP omits cached symbol drawing visibility or generation settings.",
                drawing, "The drawing geometry and current text properties are retained.");
    }
}

void DipEncoder::cached_definition(const Record& definition, const Record& pin_pattern,
                                   const PcbCachePadLayout& pin_layout, const PcbCachePadLayout& own_layout) {
    const auto part = definition.child("Part"), pattern = child(definition, "Pattern");
    flags(part, {"Enabled"}, true);
    integers(part, {"PartType"});
    texts(part, {"PartName"});
    integers(part, {"ShowNumbers", "Type", "Number1", "Number2"});
    numbers(part, {"Width", "Height"});
    texts(part, {"Name", "RefDes", "Value"});
    flags(part, {"LockProperties"});
    const auto connections = pcb_children(pattern, "InternalConnections", "IntCon");
    count(connections.size());
    for (const auto& connection : connections) {
        if (!connection.target("Pad1") || !connection.target("Pad2"))
            throw ReferenceError("DIP cache internal connection requires two current pads");
        integer(own_layout.key(connection.integer("X")));
        integer(own_layout.key(connection.integer("Y")));
    }
    cached_parameters(pattern);
    numbers(part, {"Origin_X", "Origin_Y"});
    const auto contour = pcb_children(pattern, "PadPoints", "pt");
    count(contour.size());
    for (const auto& point : contour) numbers(point, {"X", "Y"});
    cached_footprint(pattern, own_layout);
    count(0); // Current footprint group data follows in the geometry extension.
    user_fields(pattern);
    const auto model = child(pattern, "Model3D");
    model_base(model);
    integers(model, {"Units"});
    integers(pattern, {"Mounting"}, -1);
    classification(pattern, "Pattern");
    possible_names(pattern);
    cached_symbol(part, pin_pattern, pin_layout);
    count(0); // Current symbol groups are written in the geometry extension.
    user_fields(part);
    report_cached_user_field_label_omissions(notices_, part);
    integers(part, {"ModelType"});
    texts(part, {"ModelString"});
    named_text_rows(part, "ModelBody", "Line", "Text");
    integers(part, {"SubfolderIndex"}, -1);
    const auto verification = std::get<Tuple>(part.get("Verification", Tuple(7, Value{false})));
    count(verification.size());
    for (const auto& choice : verification) out_.boolean(std::get<bool>(choice));
    texts(part, {"Datasheet", "Manufacturer"});
    classification(part, "Component");
    if (pattern.valid()) {
        for (const auto field : {"Value", "Datasheet", "RefDes"})
            if (pattern.has(field) && !pattern.text(field).empty())
                notices_.add("cached-pattern-metadata", "DIP omits independent footprint metadata.", pattern,
                    "The shared cached symbol and physical footprint data are retained.");
        if (optional_boolean(pattern, "Sided", false))
            notices_.add("cached-pattern-metadata", "DIP omits the independent cached footprint side setting.", pattern,
                "Individual pad settings are retained.");
    }
}

std::int64_t DipEncoder::cached_group(const Record& record) const {
    if (!record.valid()) return -1;
    const auto selected = record.get("Group");
    const auto key = record.integer("GroupId");
    if (const auto* group = std::get_if<Record>(&selected)) {
        if (!group->boolean("Enabled")) throw ReferenceError("DIP cache group assignment requires an enabled target");
    } else if (std::holds_alternative<UnresolvedReference>(selected)) {
        const auto collection = record.parent();
        const auto owner = collection ? collection->parent() : std::nullopt;
        const bool symbol = owner && owner->kind() == "Part";
        const auto groups = owner ? child(*owner, symbol ? "Groups" : "Pattern_Groups") : Record{};
        const auto count = groups.valid() ? groups.child_count("pt") : 0;
        if (key >= 0 && static_cast<std::uint64_t>(key) < count)
            throw ReferenceError("DIP unavailable group selection would land in an occupied group slot");
        if (empty_cached_symbol_group(symbol, count, key))
            notices_.add("empty-cached-symbol-group", "Retained group zero for a symbol with no groups.", record,
                "No group assignment is required.", Severity::info);
        else notices_.add("unresolved-local-group", "Retained an unavailable cached group index.", record,
            "Assign a current group to repair the selection.");
    }
    return key;
}

void DipEncoder::local_groups(const Record& owner, std::string_view collection) {
    const auto groups = pcb_children(owner, collection, "pt");
    count(groups.size());
    for (const auto& group : groups) {
        flags(group, {"Enabled"}, true);
        count(group.ordinal());
        numbers(group, {"X", "Y"});
    }
}

void DipEncoder::cache_masks() {
    for (const auto& slot : cache_slots()) for (const auto& definition : slot.definitions) {
        const auto pattern = child(definition, "Pattern");
        const PcbCachePadLayout own(pattern);
        const auto& pads = definition == slot.definitions.front() ? slot.pads : own;
        pads.visit(pattern, [&](const Record& pad, std::size_t) { pad_mask_states(pad, true); });
    }
}

void DipEncoder::cache_geometry() {
    for (const auto& slot : cache_slots()) for (const auto& definition : slot.definitions) {
        const auto pattern = child(definition, "Pattern"), part = definition.child("Part");
        flags(pattern, {"OriginCross", "OriginCircle"}, true);
        integers(pattern, {"OriginCommon"}, 1);
        integers(pattern, {"OriginCourtyard"});
        texts(pattern, {"Name_Description", "Name_Unique", "RecoveryCode"});
        flags(pattern, {"RecoveryCode_Generator", "RecoveryCode_Model"}, true);
        texts(pattern, {"Pattern_Manufacturer"});
        default_pad_extension(pattern);
        const PcbCachePadLayout own(pattern);
        const auto& pads = definition == slot.definitions.front() ? slot.pads : own;
        pads.visit(pattern, [&](const Record& pad, std::size_t) {
            integer(cached_group(pad));
            pad_shape_extension(pad);
        });
        footprint_slots(pattern, "Shapes", "Shape", [&](const Record& drawing) {
            footprint_drawing_extension(drawing, {});
            integer(cached_group(drawing));
        });
        footprint_slots(pattern, "Holes", "Hole", [&](const Record& hole) { integer(cached_group(hole)); });
        for (const auto& dimension : pcb_children(pattern, "Dimensions", "Dimension")) integer(cached_group(dimension));
        local_groups(pattern, "Pattern_Groups");
        model_extensions(child(pattern, "Model3D"));

        for (const auto& pin : pcb_children(part, "Pins", "Pin")) integer(cached_group(pin));
        for (const auto& drawing : pcb_children(part, "Shapes", "Shape")) {
            drawing_text_extensions(drawing);
            integer(cached_group(drawing));
        }
        local_groups(part, "Groups");
    }
}

void DipEncoder::cache_pin_rotations() {
    for (const auto& slot : cache_slots()) for (const auto& definition : slot.definitions)
        for (const auto& pin : pcb_children(definition.child("Part"), "Pins", "Pin")) {
            integral_number(pin, "PinNameRotate");
            integral_number(pin, "PinNumRotate");
        }
}

} // namespace diptrace::detail
