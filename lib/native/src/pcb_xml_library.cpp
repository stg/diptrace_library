#include "pcb_xml_library.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
#include "generated/pcb_xml_declarations.inc"

const RecordInit& pattern_defaults() {
    static const auto prototype = [] {
        auto pattern = pattern::new_pattern();
        std::erase_if(pattern.values, [](const NamedValue& field) { return field.name == "Verification"; });
        pattern.values.insert(pattern.values.end(), {{"Width", 0.}, {"Height", 0.}, {"Pattern_CategoryIndex", -1},
            {"Pattern_CategoryName", u""}});
        omit_empty_pcb_paste_segments(pattern);
        for (auto& child : pattern.children) {
            if (child.name == "InternalConnections") child.record.type = "LibraryInternalConnections";
            if (child.name == "Pattern_Groups") child.record.type = "PcbLocalGroups";
            if (child.name == "Pattern_CategoryTypes") child.record.type = "Classifications";
        }
        return pattern;
    }();
    return prototype;
}

bool physical_width(const LibraryXMLHeader& header) {
    return xml_application(header.version.value_or(""), pcb_xml_families, pcb_xml_default, "pcb", "dipxml").compare({5, 3, 5, 0}) >= 0;
}

bool reconstructable_groups(LibraryImport& rows, LibraryImport::Node pattern, std::span<const LibraryImport::Node> groups) {
    constexpr auto type = "PcbLocalGroup";
    if (std::ranges::any_of(groups, [&](auto group) {
        return rows.number(type, group, "X") != 0. || rows.number(type, group, "Y") != 0.;
    })) return false;
    // A physical template used only by a placement can be released when
    // every group is exactly reproducible from that placement's memberships.
    std::vector<std::size_t> membership(groups.size());
    auto& assembly = rows.assembler();
    struct Members { std::string_view section, kind, record; };
    for (const auto& [section, kind, record] : {Members{"Pads", "Pad", "LibraryPad"},
            {"Shapes", "Shape", "LibraryPatternDrawing"}, {"Holes", "Hole", "LibraryHole"},
            {"Dimensions", "Dimension", "LibraryDimension"}}) {
        const auto collection = rows.child(pattern, section);
        if (!collection) continue;
        const auto field = rows.field(record, "Group");
        for (const auto member : rows.children(*collection, kind)) {
            if (assembly.unresolved(member, field)) return false;
            if (const auto selected = assembly.target_ordinal(member, field)) ++membership.at(*selected);
        }
    }
    return std::ranges::all_of(membership, [](auto count) { return count >= 2; });
}
} // namespace

PcbXmlLibrary::Resources PcbXmlLibrary::read_resources(XmlSource bytes, LibraryImport& rows,
        Node cache, LengthUnit units, const Diagnostics& diagnostics) {
    constexpr std::string_view components_path[]{"Source", "Library"};
    constexpr std::string_view component_collections[]{"Library", "Components", "SubFolders"};
    constexpr std::string_view patterns_path[]{"Source", "Library", "Library"};
    constexpr std::string_view pattern_collections[]{"Patterns"};
    LibraryXMLHeader inherited;
    inherited.units = units;
    auto components = read_xml_library_resources_at(bytes, rows, cache, pattern_defaults(),
        {"DipTrace-ComponentLibrary", "dipxml", component_collections, xml_physical_vocabulary(), diagnostics, true},
        inherited, components_path, "Categories");
    if (!components) throw xml::Error({0, 1, 0}, "missing PCB component library");
    inherited.units = components->header.units;
    auto patterns = read_xml_library_resources_at(bytes, rows, cache, pattern_defaults(),
        {"DipTrace-PatternLibrary", "dipxml", pattern_collections, xml_physical_vocabulary(), diagnostics, true},
        inherited, patterns_path, "PatternCategories");
    if (!patterns) throw xml::Error({0, 1, 0}, "missing PCB pattern library");
    for (auto* library : {&*components, &*patterns}) {
        for (auto& [name, style] : library->pad_styles) omit_empty_pcb_paste_segments(style);
    }
    return {std::move(*components), std::move(*patterns)};
}

PcbXmlLibrary::PcbXmlLibrary(XmlSource bytes, LibraryImport& rows, Node board,
        LengthUnit units, const Diagnostics& diagnostics)
    : rows_(rows), diagnostics_(diagnostics), cache_(rows_.append("CacheLibrary", board, "CacheLib")),
      slots_(rows_.append("Slots", cache_, "Slots")), links_(rows_.append("DesignCacheLinks", board, "DesignCache_Links")),
      resources_(read_resources(bytes, rows_, cache_, units, diagnostics)), pattern_width_(physical_width(resources_.patterns.header)),
      component_width_(physical_width(resources_.components.header)) {}

void PcbXmlLibrary::start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    if (resource_depth_) { ++resource_depth_; return; }
    if (footprint_) return footprint_->start(name, attributes, at);
    if (symbol_) return symbol_->start(name, attributes, at);
    const auto push = [&](Tag tag) { frames_.push_back({tag, std::string(name), XMLFields(attributes, xml_physical_vocabulary(), name, at), at}); };
    if (frames_.empty()) {
        if (name != "Library") throw xml::Error(at, "expected PCB component library");
        return push(Tag::library);
    }
    auto& parent = frames_.back();
    if (parent.tag == Tag::patterns && name == "Pattern") {
        if (!patterns_collection_) patterns_collection_ = rows_.append("Patterns", cache_, "Patterns");
        current_pattern_ = rows_.append_tree(pattern_defaults(), *patterns_collection_, "Pattern");
        footprint_ = std::make_unique<XmlFootprintInput>(rows_, *current_pattern_, resources_.patterns, pattern_width_,
            diagnostics_, "dipxml", used_styles_, &rows_, XmlFootprintTarget::pcb_cache);
        return footprint_->start(name, attributes, at);
    }
    if (parent.tag == Tag::component && name == "Part") {
        const auto definition = rows_.append("LibraryDefinition", parts_.back().node, "Definition");
        symbol_.emplace(rows_, definition, resources_.components.categories, LengthScale(resources_.components.header.units),
            component_width_, diagnostics_, at, XmlSymbolTarget::pcb_cache);
        return symbol_->start(name, attributes, at);
    }
    if (parent.tag == Tag::components && name == "Component") {
        parts_.push_back({rows_.append("LibrarySlot", slots_, "Slot", {{"LibPath", u""}, {"VariablePath", u""}})});
        return push(Tag::component);
    }
    if (parent.tag == Tag::folders && name == "Item") return push(Tag::folder);
    if (parent.tag == Tag::library || parent.tag == Tag::pattern_library) {
        if (name == "Categories" || (parent.tag == Tag::pattern_library && name == "PadStyles")) {
            parent.fields.claim(name, at);
            resource_depth_ = 1;
            return;
        }
        if (parent.tag == Tag::library) {
            if (name == "Library") { parent.fields.claim(name, at); return push(Tag::pattern_library); }
            if (name == "Components") { parent.fields.claim(name, at); return push(Tag::components); }
            if (name == "SubFolders") {
                parent.fields.claim(name, at);
                folders_ = rows_.append("Subfolders", cache_, "Subfolders");
                return push(Tag::folders);
            }
        } else if (name == "Patterns") { parent.fields.claim(name, at); return push(Tag::patterns); }
        if (attributes.empty()) return push(Tag::scalar);
    }
    throw xml::Error(at, "unexpected PCB library element: " + std::string(name));
}

void PcbXmlLibrary::end(std::string_view name, xml::Position at) {
    if (resource_depth_) { --resource_depth_; return; }
    if (footprint_) {
        footprint_->end(name, at);
        if (footprint_->complete()) {
            if (!patterns_.try_emplace(footprint_->key(), Pattern{*current_pattern_, footprint_->take_member_ordinals()}).second)
                throw xml::Error(at, "duplicate PCB XML pattern style");
            footprint_.reset();
            current_pattern_.reset();
        }
        return;
    }
    if (symbol_) {
        symbol_->end(name, at);
        if (symbol_->complete()) {
            parts_.back().variants.push_back(symbol_->take());
            symbol_.reset();
        }
        return;
    }
    auto row = std::move(frames_.back());
    frames_.pop_back();
    auto& fields = row.fields;
    switch (row.tag) {
    case Tag::library: case Tag::pattern_library:
        for (const auto field : {"Type", "Version", "Units"}) (void)fields.text(field, u"");
        if (row.tag == Tag::library) complete_ = true;
        break;
    case Tag::component:
        (void)fields.integer("Id", 0);
        (void)fields.text("ComponentStyle", u"");
        break;
    case Tag::folder:
        (void)rows_.append("LibrarySubfolder", *folders_, "Folder", {{"Name", unicode::from_utf8(row.text)}});
        break;
    case Tag::scalar: {
        auto& parent = frames_.back();
        const auto role = xml_content_role(xml_physical_vocabulary(), parent.name, row.name);
        parent.fields.insert(std::move(row.name), std::move(row.text), role, row.position);
        break;
    }
    default: break;
    }
    fields.finish();
}

void PcbXmlLibrary::text(std::string_view value, xml::Position at) {
    if (resource_depth_) return;
    if (footprint_) return footprint_->text(value, at);
    if (symbol_) return symbol_->text(value, at);
    auto& row = frames_.back();
    if (row.tag == Tag::scalar || row.tag == Tag::folder) row.text.append(value);
    else if (value.find_first_not_of(" \r\n\t") != value.npos) throw xml::Error(at, "unexpected PCB library text");
}

PcbXmlLibrary::Pads PcbXmlLibrary::attach_pattern(const XmlCachedVariant& variant) {
    if (!variant.pattern_style) {
        if (!variant.pad_connections.empty()) throw xml::Error(variant.position, "PCB internal connections need a footprint definition");
        return {};
    }
    const auto found = patterns_.find(*variant.pattern_style);
    if (found == patterns_.end()) throw xml::Error(variant.position, "unavailable PCB XML pattern style");
    auto& source = found->second;
    source.used = true;
    const auto pattern = rows_.assembler().copy_subtree(source.node, variant.definition, "Pattern");
    const auto pads = rows_.children(*rows_.child(pattern, "Pads"), "Pad");
    Pads by_key;
    by_key.reserve(pads.size());
    for (const auto pad : pads) by_key.emplace(rows_.integer("LibraryPad", pad, "Id"), pad);
    const auto connections = *rows_.child(pattern, "InternalConnections");
    for (const auto& keys : variant.pad_connections) {
        const auto first = by_key.find(keys.front()), second = by_key.find(keys.back());
        if ((keys.front() >= 0 && first == by_key.end()) || (keys.back() >= 0 && second == by_key.end()))
            throw xml::Error(variant.position, "unavailable PCB XML internal connection pad");
        const auto connection = rows_.append("PcbInternalConnectionDefinition", connections, "IntCon");
        if (first != by_key.end()) rows_.resolve(connection, "Pad1", first->second);
        if (second != by_key.end()) rows_.resolve(connection, "Pad2", second->second);
    }
    return by_key;
}

void PcbXmlLibrary::bind_pins(Node part, const Pads& primary, xml::Position at) {
    if (rows_.integer("CachedPart", part, "PartType") != 0) return;
    for (const auto pin : rows_.children(*rows_.child(part, "Pins"), "Pin")) {
        const auto key = rows_.integer("LibraryPin", pin, "Pad");
        if (key < 0) continue;
        const auto pad = primary.find(key);
        if (pad != primary.end()) rows_.resolve(pin, "Pad", pad->second);
        else if (key == 0) throw xml::Error(at, "unavailable PCB XML symbol pad key zero");
        else {
            rows_.update("LibraryPin", pin, {{"Pad", std::int64_t{-1}}});
            if (diagnostics_.report) diagnostics_.report->notices.push_back({"unavailable-symbol-pin-pad", "dipxml",
                "Cleared a symbol pin assignment to an unavailable footprint pad.", {rows_.assembler().path(pin)},
                "The symbol pin remains unassigned.",
                Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
        }
    }
}

void PcbXmlLibrary::finish_slot(const Slot& slot) {
    const std::pair<std::u16string, std::u16string>* library_path = nullptr;
    Pads primary;
    for (std::size_t ordinal = 0; ordinal < slot.variants.size(); ++ordinal) {
        const auto& variant = slot.variants[ordinal];
        if (variant.library_path) {
            if (library_path && *library_path != *variant.library_path)
                throw xml::Error(variant.position, "PCB component variants have differing library paths");
            library_path = &*variant.library_path;
        }
        auto pads = attach_pattern(variant);
        if (ordinal == 0) primary = std::move(pads);
    }
    if (library_path) rows_.update("LibrarySlot", slot.node, {{"LibPath", library_path->first}, {"VariablePath", library_path->second}});
    if (!primary.empty()) {
        rows_.resolve(slot.node, "PinDefinition", slot.variants.front().definition);
        for (const auto& variant : slot.variants) bind_pins(variant.part, primary, variant.position);
    }
    const auto link = rows_.append("DesignCacheLink", links_, "Link");
    rows_.resolve(link, "Slot", slot.node);
}

PcbXmlLibrary::PlacementTemplate PcbXmlLibrary::placement_template(std::u16string_view key, xml::Position at,
        std::optional<std::int64_t> type) {
    const auto found = patterns_.find(key);
    if (found == patterns_.end()) throw xml::Error(at, "unavailable PCB XML placement footprint style");
    auto& pattern = found->second;
    pattern.placed = true;
    // The via construction replaces the template's pads. Ordinary placement
    // copies all four classes of member geometry into its current footprint.
    pattern.supplies_placed_groups |= type.value_or(rows_.integer("Pattern", pattern.node, "Type")) != static_via_type;
    return {pattern.node, &pattern.members};
}

void PcbXmlLibrary::finish() {
    for (const auto& slot : parts_) finish_slot(slot);
    std::vector<Node> copied;
    for (const auto& [key, pattern] : patterns_) {
        (void)key;
        if (pattern.used) {
            copied.push_back(pattern.node);
        } else if (pattern.placed) {
            const auto groups = rows_.children(*rows_.child(pattern.node, "Pattern_Groups"), "pt");
            if (groups.empty() || (pattern.supplies_placed_groups && reconstructable_groups(rows_, pattern.node, groups)))
                copied.push_back(pattern.node);
        }
    }
    if (!copied.empty()) rows_.assembler().erase_closed_subtrees(copied);
    if (patterns_collection_ && rows_.children(*patterns_collection_).empty()) rows_.assembler().erase_leaf(*patterns_collection_);

    std::optional<Node> collection;
    const auto& styles = resources_.patterns;
    for (const auto& key : styles.pad_style_order) {
        if (used_styles_.contains(key)) continue;
        if (!collection) collection = rows_.append("PadStyles", cache_, "PadStyles");
        auto editable = styles.pad_styles.at(key);
        editable.type = "PadStyle";
        editable.values.push_back({"Name", key});
        (void)rows_.append_tree(editable, *collection, "PadStyle");
    }
}

} // namespace diptrace::detail
