#include "schematic_xml_library.hpp"
#include "schematic_schema.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/pattern_revision.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {

const RecordInit& pattern_defaults() {
    static const auto defaults = [] {
        auto part = default_schematic_part();
        return std::move(std::ranges::find(part.children, "Pattern", &ChildInit::name)->record);
    }();
    return defaults;
}

bool physical_width(const LibraryXMLHeader& header) {
    return library_xml_physical_width(header.version.value_or(""), schematic_xml_input_families,
        schematic_xml_physical_width_since, schematic_xml_physical_width_since, "schematic", "dchxml");
}

} // namespace

SchematicXmlLibrary::Resources SchematicXmlLibrary::read_resources(XmlSource bytes,
        LibraryImport& rows, Node cache, LengthUnit document_units, const Diagnostics& diagnostics) {
    constexpr std::string_view components_path[]{"Source", "Library"};
    constexpr std::string_view component_collections[]{"Library", "Components", "SubFolders"};
    constexpr std::string_view patterns_path[]{"Source", "Library", "Library"};
    constexpr std::string_view pattern_collections[]{"Patterns"};
    LibraryXMLHeader inherited;
    inherited.units = document_units;
    auto components = read_xml_library_resources_at(bytes, rows, cache, pattern_defaults(),
        {"DipTrace-ComponentLibrary", "dchxml", component_collections, xml_physical_vocabulary(), diagnostics, true},
        inherited, components_path, "Categories");
    if (!components) throw xml::Error({0, 1, 0}, "missing schematic component library");
    inherited.units = components->header.units;
    auto patterns = read_xml_library_resources_at(bytes, rows, cache, pattern_defaults(),
        {"DipTrace-PatternLibrary", "dchxml", pattern_collections, xml_physical_vocabulary(), diagnostics, true},
        inherited, patterns_path, "PatternCategories");
    if (!patterns) throw xml::Error({0, 1, 0}, "missing schematic pattern library");
    return {std::move(*components), std::move(*patterns)};
}

SchematicXmlLibrary::SchematicXmlLibrary(XmlSource bytes, LibraryImport& rows, Node cache,
        LengthUnit document_units, const Diagnostics& diagnostics)
    : rows_(rows), cache_(cache), diagnostics_(diagnostics), resources_(read_resources(bytes, rows, cache, document_units, diagnostics)),
      pattern_width_(physical_width(resources_.patterns.header)), component_width_(physical_width(resources_.components.header)) {}

void SchematicXmlLibrary::open_pattern() {
    if (!patterns_) patterns_ = rows_.append("Patterns", cache_, "Patterns");
    pattern_ = rows_.append_tree(pattern_defaults(), *patterns_, "Pattern");
    current_ = std::make_unique<XmlFootprintInput>(rows_, *pattern_, resources_.patterns, pattern_width_, diagnostics_,
        "dchxml", used_styles_, &rows_, XmlFootprintTarget::schematic_cache);
}

void SchematicXmlLibrary::finish_pattern(xml::Position at) {
    if (!pattern_keys_.try_emplace(current_->key(), Pattern{*pattern_}).second)
        throw xml::Error(at, "duplicate XML pattern style");
    current_.reset();
}

void SchematicXmlLibrary::open_component() {
    first_variant_ = variants_.size();
    slot_starts_.push_back(first_variant_);
    slot_ = rows_.append("LibrarySlot", rows_.child(cache_, "Slots").value(), "Slot", {{"LibPath", u""}, {"VariablePath", u""}});
}

void SchematicXmlLibrary::finish_component(XMLFields& fields, xml::Position at) {
    (void)fields.integer("Id", 0);
    // A cached slot has one library path, supplied by its first part.
    if (first_variant_ < variants_.size()) {
        const auto& path = variants_[first_variant_].library_path;
        if (path) rows_.update("LibrarySlot", *slot_, {{"LibPath", path->first}, {"VariablePath", path->second}});
    }
    auto key = fields.required("ComponentStyle").text();
    if (!component_keys_.try_emplace(std::move(key), Component{first_variant_, variants_.size() - first_variant_}).second)
        throw xml::Error(at, "duplicate XML component style");
    slot_.reset();
}

void SchematicXmlLibrary::open_symbol(xml::Position at) {
    const auto definition = rows_.append("LibraryDefinition", *slot_, "Definition");
    symbol_.emplace(rows_, definition, resources_.components.categories, LengthScale(resources_.components.header.units),
        component_width_, diagnostics_, at);
}

void SchematicXmlLibrary::finish_symbol() {
    variants_.push_back(symbol_->take());
    datasheet_uses_.push_back(DatasheetUse::unused);
    symbol_.reset();
}

std::optional<SchematicXmlLibrary::Selection> SchematicXmlLibrary::definition(std::u16string_view style, std::int64_t variant) const {
    const auto found = component_keys_.find(style);
    if (found == component_keys_.end() || variant < 0 || static_cast<std::uint64_t>(variant) >= found->second.count) return {};
    const auto index = found->second.first_variant + static_cast<std::size_t>(variant);
    return Selection{variants_[index].definition, index};
}

void SchematicXmlLibrary::record_placement(Selection definition, Node part) {
    auto& use = datasheet_uses_[definition.index];
    if (use == DatasheetUse::different) return;
    const auto link = rows_.get("CachedPart", variants_[definition.index].part, "Datasheet");
    use = link == rows_.get("Part", part, "Datasheet") ? DatasheetUse::matching : DatasheetUse::different;
}

void SchematicXmlLibrary::consolidate_placement_datasheets(std::size_t cache_count) {
    if (cache_count >= slot_starts_.size()) return;
    // Styles after the active cache can carry links on behalf of placed
    // parts. Keep the link on the placements when every use agrees.
    for (auto index = slot_starts_[cache_count]; index < variants_.size(); ++index) {
        if (datasheet_uses_[index] != DatasheetUse::matching) continue;
        const auto part = variants_[index].part;
        if (rows_.get("CachedPart", part, "Datasheet") != Value{u""})
            rows_.update("CachedPart", part, {{"Datasheet", u""}});
    }
}

void SchematicXmlLibrary::bind_hierarchy(std::span<const Node> pages, const PlacedPartLookup& lookup) {
    for (const auto& variant : variants_) bind_imported_hierarchy_block(rows_, variant.part, true, pages, lookup);
}

void SchematicXmlLibrary::attach_footprint(const XmlCachedVariant& variant) {
    std::optional<Node> pattern;
    std::map<std::int64_t, Node> pads;
    if (variant.pattern_style) {
        const auto found = pattern_keys_.find(*variant.pattern_style);
        if (found == pattern_keys_.end()) throw xml::Error(variant.position, "unavailable XML pattern style");
        found->second.used = true;
        pattern = rows_.assembler().copy_subtree(found->second.node, variant.definition, "Pattern");
        const auto pad_list = rows_.child(*pattern, "Pads").value();
        const auto id = rows_.field("Pad", "Id");
        for (const auto pad : rows_.children(pad_list, "Pad"))
            if (rows_.assembler().has(pad, id)) pads.emplace(rows_.integer("Pad", pad, "Id"), pad);
    } else {
        pattern = rows_.append_tree(pattern_defaults(), variant.definition, "Pattern");
        append_schematic_footprint_boundary(rows_, *pattern);
        append_schematic_footprint_boundary(rows_, *pattern);
    }

    const auto bind = [&](Node source, std::string_view type, std::string_view role, std::int64_t key) {
        if (key < 0) return;
        if (const auto target = pads.find(key); target != pads.end()) rows_.resolve(source, role, target->second);
        else rows_.update(type, source, {{std::string(role), UnresolvedReference{{{"Index", key}}}}});
    };
    const auto connections = rows_.child(*pattern, "InternalConnections").value();
    for (const auto& [first, second] : variant.pad_connections) {
        const auto connection = rows_.append("InternalConnection", connections, "IntCon", {{"Pad1", first}, {"Pad2", second}});
        if (variant.pattern_style) {
            bind(connection, "InternalConnection", "Pad1", first);
            bind(connection, "InternalConnection", "Pad2", second);
        }
    }
    if (pads.empty() || rows_.integer("CachedPart", variant.part, "PartType") != 0) return;
    const auto pins = rows_.child(variant.part, "Pins").value();
    for (const auto pin : rows_.children(pins, "Pin")) bind(pin, "CachedPin", "Pad", rows_.integer("CachedPin", pin, "Pad"));
}

void SchematicXmlLibrary::folder(std::u16string name) {
    const auto folders = rows_.child(cache_, "Subfolders").value();
    (void)rows_.append("LibrarySubfolder", folders, "Folder", {{"Name", std::move(name)}});
}

void SchematicXmlLibrary::finish() {
    for (const auto& variant : variants_) attach_footprint(variant);
    std::vector<Node> used_patterns;
    for (const auto& [key, pattern] : pattern_keys_) {
        (void)key;
        if (pattern.used) used_patterns.push_back(pattern.node);
    }
    rows_.assembler().erase_closed_subtrees(used_patterns);
    if (patterns_ && rows_.children(*patterns_).empty()) rows_.assembler().erase_leaf(*patterns_);

    const auto& resources = resources_.patterns;
    if (rows_.children(resources.categories).empty()) rows_.assembler().erase_leaf(resources.categories);
    std::optional<Node> collection;
    for (const auto& key : resources.pad_style_order) {
        if (used_styles_.contains(key)) continue;
        if (!collection) collection = rows_.append("PadStyles", cache_, "PadStyles");
        auto editable = resources.pad_styles.at(key);
        editable.type = "PadStyle";
        editable.values.push_back({"Name", key});
        (void)rows_.append_tree(editable, *collection, "PadStyle");
    }
}

} // namespace diptrace::detail
