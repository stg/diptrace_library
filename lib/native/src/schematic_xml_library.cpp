#include "schematic_xml_library.hpp"
#include "schematic_schema.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/schematic.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {

const RecordInit& pattern_defaults() {
    static const auto defaults = [] {
        auto part = default_schematic_part();
        return std::move(std::ranges::find(part.children, "Pattern", &ChildInit::name)->record);
    }();
    return defaults;
}

enum class UnattachedPattern { ordinary, secondary, hierarchy };

const RecordInit& unattached_pattern(UnattachedPattern kind = UnattachedPattern::ordinary, bool current_defaults = false) {
    const auto make = [](UnattachedPattern kind, bool recovery) {
        const auto set = [](RecordInit& record, std::initializer_list<NamedValue> fields) {
            for (const auto& field : fields)
                std::ranges::find(record.values, field.name, &NamedValue::name)->value = field.value;
        };
        const auto child = [](RecordInit& record, std::string_view kind) -> RecordInit& {
            return std::ranges::find(record.children, kind, &ChildInit::name)->record;
        };
        auto pattern = pattern_defaults();
        const bool hierarchy = kind == UnattachedPattern::hierarchy;
        const std::int64_t zero = 0;
        set(pattern, {{"Width", .0001}, {"Height", .0001}, {"OriginCross", false}, {"OriginCircle", false},
            {"OriginCommon", zero}, {"RecoveryCode_Generator", recovery}, {"RecoveryCode_Model", recovery},
            {"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}, {"PadMask_Percent", 0.}, {"PadMask_EdgeGap", 0.},
            {"PadMask_SegmentGap", 0.}, {"PadMask_SegmentSide", 0.}, {"Mounting", zero}, {"Pattern_CategoryIndex", zero}});
        auto& model = child(pattern, "Model3D");
        set(model, {{"AutoColor", zero}});
        set(child(model, "Zoom"), {{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
        if (kind != UnattachedPattern::secondary)
            child(pattern, "Pads").children = {{"Pad", schematic_xml_boundary_pad()}, {"Pad", schematic_xml_boundary_pad()}};
        if (hierarchy) {
            // Hierarchy symbols have a diagram-only footprint block with
            // inherited mask settings and empty drawing and hole slots.
            set(pattern, {{"CustomSwell_New", -1000.}, {"CustomShrink_New", -1000.},
                {"PadMask_Percent", 50.}, {"PadMask_EdgeGap", .9}, {"PadMask_SegmentGap", .6}, {"PadMask_SegmentSide", 3.},
                {"PadWidth", -1.}, {"PadHeight", -1.}, {"PadHole", -1.}, {"PadHoleH", -1.}});
            auto shape = default_schematic_footprint_drawing();
            set(shape, {{"FontScale", 0.}, {"FontSize", 0.}, {"FontWidth", 0.},
                {"LineSpacing", 0.}, {"VectorFont", false}, {"Width", 0.}});
            shape.values.push_back({"GroupRef", zero});
            child(pattern, "Shapes").children = {{"Shape", shape}, {"Shape", std::move(shape)}};
            RecordInit hole{"Hole", {{"Enabled", false}, {"Locked", false}, {"X", 0.}, {"Y", 0.},
                {"Diam", 0.}, {"HoleDiam", 0.}, {"GroupRef", zero}}, {}};
            child(pattern, "Holes").children = {{"Hole", hole}, {"Hole", std::move(hole)}};
        }
        return pattern;
    };
    static const auto ordinary = make(UnattachedPattern::ordinary, false);
    static const auto current = make(UnattachedPattern::ordinary, true);
    static const auto secondary = make(UnattachedPattern::secondary, false);
    static const auto hierarchy = make(UnattachedPattern::hierarchy, true);
    switch (kind) {
        case UnattachedPattern::secondary: return secondary;
        case UnattachedPattern::hierarchy: return hierarchy;
        case UnattachedPattern::ordinary: return current_defaults ? current : ordinary;
    }
    return ordinary;
}

bool same_pattern_data(const Record& first, const Record& second, bool cleared_pad_slots = false) {
    const auto fields = first.field_names();
    if (first.type() != second.type() || fields != second.field_names()
        || !std::ranges::all_of(fields, [&](auto field) {
            const auto saved = first.get(field), expected = second.get(field);
            if (saved == expected) return true;
            if (!cleared_pad_slots || first.kind() != "Pad") return false;
            if (field == "Number_New") return saved == Value{std::int64_t{-1}} && expected == Value{std::int64_t{0}};
            // Neither boundary row can belong to a group. Cached DCH
            // footprints also save zero in this unused selector.
            return field == "Group" && saved == Value{std::int64_t{0}} && expected == Value{std::int64_t{-1}};
        }))
        return false;
    const auto content = [](const Record& owner) {
        auto children = owner.children();
        // The formats can create empty containers and assemble separate
        // collections in different orders. Keep the order within each kind.
        std::erase_if(children, [](const Record& child) { return !child.child_count() && child.field_names().empty(); });
        std::stable_sort(children.begin(), children.end(), [](const Record& a, const Record& b) { return a.kind() < b.kind(); });
        return children;
    };
    return std::ranges::equal(content(first), content(second), [&](const Record& a, const Record& b) {
        return a.kind() == b.kind() && same_pattern_data(a, b, cleared_pad_slots);
    });
}

Record pattern_sample(const RecordInit& initial, bool add_boundaries = false) {
    LibraryImport rows(schematic::schema(), schematic_import_prototype);
    const auto root = rows.append("Pattern", std::nullopt, {}, initial.values);
    for (const auto& child : initial.children) (void)rows.append_tree(child.record, root, child.name);
    if (add_boundaries) {
        append_schematic_footprint_boundary(rows, root);
        append_schematic_footprint_boundary(rows, root);
    }
    return rows.finish().root();
}

bool physical_width(const LibraryXMLHeader& header) {
    return library_xml_physical_width(header.version.value_or(""), schematic_xml_input_families,
        schematic_xml_physical_width_since, schematic_xml_physical_width_since, "schematic", "dchxml");
}

} // namespace

const RecordInit& unattached_cached_schematic_pattern() {
    return unattached_pattern(UnattachedPattern::secondary);
}

bool is_default_secondary_schematic_footprint(const Record& pattern) {
    static const auto empty = pattern_sample(unattached_cached_schematic_pattern());
    return same_pattern_data(pattern, empty);
}

bool is_empty_secondary_schematic_projection(const Record& source, const Record& reopened) {
    return is_default_secondary_schematic_footprint(reopened)
        && is_unattached_schematic_pattern(source, UnattachedPatternContext::secondary);
}

bool is_legacy_unattached_net_port_projection(const Record& source, const Record& reopened) {
    static const auto defaults = pattern_sample(unattached_pattern());
    return is_unattached_schematic_pattern(source, UnattachedPatternContext::net_port)
        && same_pattern_data(reopened, defaults);
}

void append_unattached_schematic_pad_slots(LibraryImport& rows, LibraryImport::Node pads) {
    (void)rows.append_tree(schematic_xml_boundary_pad(), pads, "Pad");
    (void)rows.append_tree(schematic_xml_boundary_pad(), pads, "Pad");
}

bool is_unattached_schematic_pattern(const Record& pattern, UnattachedPatternContext context) {
    if (!pattern.text("Name").empty() || !pattern.child_count("Pads")) return false;
    const auto pads = pattern.child("Pads").child_count("Pad");
    if (pads != 0 && pads != 2) return false;
    if (pads == 0 || context == UnattachedPatternContext::net_port) {
        // A saved symbol without a footprint can carry the minimum extents
        // and unset model units with otherwise standard authoring defaults.
        // Net ports and inherited secondary units can also have zero zoom.
        // The net port's ASC readback adds the two inactive pad boundaries.
        const auto legacy = [](bool boundaries, double zoom) {
            auto initial = pattern_defaults();
            if (boundaries) {
                auto& table = std::ranges::find(initial.children, "Pads", &ChildInit::name)->record.children;
                table = {{"Pad", cleared_schematic_pad_slot()}, {"Pad", cleared_schematic_pad_slot()}};
            }
            auto footprint = pattern_sample(initial);
            footprint.update({{"Width", .0001}, {"Height", .0001}});
            auto model = footprint.child("Model3D");
            model.set("Units", std::int64_t{-1});
            model.child("Zoom").update({{"X", zoom}, {"Y", zoom}, {"Z", zoom}});
            return footprint;
        };
        if (pads == 0) {
            static const auto empty = legacy(false, 1.);
            if (same_pattern_data(pattern, empty)) return true;
            if (context != UnattachedPatternContext::ordinary) {
                static const auto empty_zero_zoom = legacy(false, 0.);
                if (same_pattern_data(pattern, empty_zero_zoom)) return true;
            }
        } else {
            static const std::array with_boundaries{legacy(true, 0.), legacy(true, 1.)};
            if (std::ranges::any_of(with_boundaries,
                    [&](const Record& expected) { return same_pattern_data(pattern, expected); })) return true;
        }
    }
    if (pads == 0) {
        static const auto authoring = pattern_sample(pattern_defaults());
        static const auto current_empty = [] {
            auto footprint = pattern_sample(unattached_cached_schematic_pattern());
            footprint.update({{"RecoveryCode_Generator", true}, {"RecoveryCode_Model", true}});
            return footprint;
        }();
        if (is_default_secondary_schematic_footprint(pattern) || same_pattern_data(pattern, authoring)
                || same_pattern_data(pattern, current_empty)) return true;
        if (context == UnattachedPatternContext::secondary) {
            // Some saved secondary units retain authoring defaults on an
            // empty footprint with minimum extents and an unset model.
            static const auto saved_secondary = [] {
                auto footprint = pattern_sample(pattern_defaults());
                footprint.update({{"Width", .0001}, {"Height", .0001}, {"Mounting", std::int64_t{0}},
                    {"Pattern_CategoryIndex", std::int64_t{0}}});
                footprint.child("Model3D").child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
                return footprint;
            }();
            return same_pattern_data(pattern, saved_secondary);
        }
        return false;
    }
    static const auto cleared = pattern_sample(unattached_pattern());
    static const auto current = pattern_sample(unattached_pattern(UnattachedPattern::ordinary, true));
    static const auto hierarchy = pattern_sample(unattached_pattern(UnattachedPattern::hierarchy));
    static const auto authoring_with_boundaries = pattern_sample(pattern_defaults(), true);
    if (same_pattern_data(pattern, cleared) || same_pattern_data(pattern, current) || same_pattern_data(pattern, hierarchy)
        || same_pattern_data(pattern, authoring_with_boundaries)) return true;

    // Both rows are reserved boundary slots. Legacy saves and ASC reopen
    // can use the cleared pad defaults with either inactive ordinal marker.
    const auto with_cleared_pads = [](UnattachedPattern kind) {
        auto candidate = unattached_pattern(kind);
        auto& table = std::ranges::find(candidate.children, "Pads", &ChildInit::name)->record.children;
        for (auto& slot : table) slot.record = cleared_schematic_pad_slot();
        return pattern_sample(candidate);
    };
    static const auto ordinary_with_cleared_pads = with_cleared_pads(UnattachedPattern::ordinary);
    static const auto hierarchy_with_cleared_pads = with_cleared_pads(UnattachedPattern::hierarchy);
    if (same_pattern_data(pattern, ordinary_with_cleared_pads, true)
            || same_pattern_data(pattern, hierarchy_with_cleared_pads, true)) return true;

    // Older binary saves can populate the boundary slots even when the
    // symbol has no footprint. Match the complete blank, including the
    // inactive slot defaults, so authored presets or geometry stay attached.
    const auto legacy_blank = [](bool secondary) {
        auto footprint = pattern_sample(pattern_defaults(), true);
        footprint.update({{"Width", .0001}, {"Height", .0001}});
        if (secondary)
            footprint.update({{"Mounting", std::int64_t{0}}, {"Pattern_CategoryIndex", std::int64_t{0}}});
        footprint.child("Model3D").child("Zoom").update({{"X", 0.}, {"Y", 0.}, {"Z", 0.}});
        for (auto pad : footprint.child("Pads").children("Pad"))
            pad.update({{"Number_New", std::int64_t{0}}, {"Standard", false}, {"PadWidth_New", 0.},
                {"PadHeight_New", 0.}, {"PadHole", 0.}, {"PadHoleH", 0.}, {"CustomSwell_New", 0.}, {"CustomShrink_New", 0.}});
        for (auto drawing : footprint.child("Shapes").children("Shape"))
            drawing.update({{"VectorFont", false}, {"FontSize", 0.}, {"FontScale", 0.},
                {"FontWidth", 0.}, {"Width", 0.}, {"TextAlign", std::int64_t{-1}}});
        return footprint;
    };
    static const auto legacy_with_boundaries = legacy_blank(false);
    if (same_pattern_data(pattern, legacy_with_boundaries)) return true;
    if (context == UnattachedPatternContext::secondary) {
        // A saved secondary can carry the empty mounting and category
        // selectors along with all six cleared footprint boundary rows.
        static const auto secondary_with_boundaries = legacy_blank(true);
        return same_pattern_data(pattern, secondary_with_boundaries);
    }
    return false;
}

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
        LengthUnit document_units, const Diagnostics& diagnostics, bool current_defaults)
    : rows_(rows), cache_(cache), diagnostics_(diagnostics), resources_(read_resources(bytes, rows, cache, document_units, diagnostics)),
      pattern_width_(physical_width(resources_.patterns.header)), component_width_(physical_width(resources_.components.header)),
      current_defaults_(current_defaults) {}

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
    placement_uses_.emplace_back();
    symbol_.reset();
}

std::optional<SchematicXmlLibrary::Selection> SchematicXmlLibrary::definition(std::u16string_view style, std::int64_t variant) const {
    const auto found = component_keys_.find(style);
    if (found == component_keys_.end() || variant < 0 || static_cast<std::uint64_t>(variant) >= found->second.count) return {};
    const auto first = found->second.first_variant;
    const auto index = first + static_cast<std::size_t>(variant);
    const auto& active = variants_[index];
    std::optional<Node> primary_pattern;
    if (variant > 0 && !active.pattern_style && active.pad_connections.empty() && variants_[first].pattern_style)
        primary_pattern = rows_.child(variants_[first].definition, "Pattern");
    return Selection{active.definition, index, primary_pattern, found->second.count > 1};
}

void SchematicXmlLibrary::record_placement(Selection definition, Node part, std::size_t cache_count) {
    // Include other parts of a physical component when checking whether all
    // of its units can regenerate one supplemental roster.
    if (cache_count < slot_starts_.size() &&
            variants_.size() - slot_starts_[cache_count] > slot_starts_.size() - cache_count)
        multipart_placements_.emplace_back(part, definition.index);
    if (cache_count >= slot_starts_.size() || definition.index < slot_starts_[cache_count]) return;
    auto& use = placement_uses_[definition.index];
    const auto& variant = variants_[definition.index];
    if (use.datasheet != DatasheetUse::independent) {
        const auto link = rows_.get("CachedPart", variant.part, "Datasheet");
        // An empty default contributes no link when a placement supplies its own.
        const bool recoverable = link == Value{u""} || link == rows_.get("Part", part, "Datasheet");
        use.datasheet = recoverable ? DatasheetUse::recoverable : DatasheetUse::independent;
    }
    if (!use.reconstructable || (definition.multipart && use.always_reconstructable)) {
        const auto reconstructable = reconstructs_style(variant, part);
        const auto numbers_match = rows_.get("CachedPart", variant.part, "ShowNumbers") ==
            rows_.get("Part", part, "ShowNumbers");
        use.reconstructable |= reconstructable && numbers_match;
        use.always_reconstructable &= reconstructable;
        use.all_numbers_match &= numbers_match;
    }
}

bool SchematicXmlLibrary::reconstructs_classification(Node symbol, Node placement) {
    const auto classifications = [&](Node owner) {
        return rows_.children(rows_.child(owner, "Component_CategoryTypes").value(), "CategoryType");
    };
    const auto name = rows_.get("CachedPart", symbol, "Component_CategoryName");
    const auto key = rows_.get("CachedPart", symbol, "Component_CategoryIndex");
    const auto style_types = classifications(symbol);
    if (name == Value{u""} && key == Value{std::int64_t{-1}} && style_types.empty()) return true;

    // XML style rows use the library catalogue's keys. Placed rows carry
    // their own labels and indices. A unique matching catalogue label can
    // regenerate the style key, including within its type and subtype scopes.
    const auto selected = [&](std::optional<Node> scope, std::string_view kind, std::string_view type,
                              const Value& label, const Value& key) -> std::optional<Node> {
        if (!scope || label == Value{u""}) return {};
        std::optional<Node> match;
        for (const auto row : rows_.children(*scope, kind)) {
            if (rows_.get(type, row, "Name") != label) continue;
            if (match || rows_.get(type, row, "Index") != key) return {};
            match = row;
        }
        return match;
    };
    const auto placed_name = rows_.get("Part", placement, "Component_CategoryName");
    const auto category = selected(resources_.components.categories, "Category", "CatalogCategory", name, key);
    if (key != rows_.get("Part", placement, "Component_CategoryIndex") && (name != placed_name || !category)) return false;
    return std::ranges::equal(style_types, classifications(placement), [&](Node a, Node b) {
        const auto label = rows_.get("CategoryType", a, "Type");
        const auto subtype = rows_.get("CategoryType", a, "SubType");
        if (label != rows_.get("CategoryType", b, "Type") || subtype != rows_.get("CategoryType", b, "SubType")) return false;
        const auto type_key = rows_.get("CategoryType", a, "TypeIndex");
        const auto subtype_key = rows_.get("CategoryType", a, "SubTypeIndex");
        const bool same_type = type_key == rows_.get("CategoryType", b, "TypeIndex");
        const bool same_subtype = subtype_key == rows_.get("CategoryType", b, "SubTypeIndex");
        if (same_type && same_subtype) return true;
        const auto type = selected(category, "Type", "CatalogType", label, type_key);
        return type && (same_subtype || selected(type, "Subtype", "CatalogSubtype", subtype, subtype_key));
    });
}

bool SchematicXmlLibrary::reconstructs_style(const XmlCachedVariant& variant, Node placement) {
    const auto symbol = variant.part;
    const auto members = [&](Node owner, std::string_view collection, std::string_view kind) {
        return rows_.children(rows_.child(owner, collection).value(), kind);
    };
    // The placement already owns its instantiated body, footprint and model.
    // Keep a style for separate labels, classifications, local groups or
    // cached text whose binding can differ from the placed caption.
    const auto kind = rows_.integer("CachedPart", symbol, "PartType");
    const bool symbol_only_port = kind == 2 && rows_.integer("Part", placement, "PartType") == kind &&
        !variant.pattern_style && variant.pad_connections.empty();
    if ((kind != 0 && kind != 1 && !symbol_only_port) ||
        rows_.integer("CachedPart", symbol, "SubfolderIndex") >= 0 ||
        !members(symbol, "Groups", "pt").empty()) return false;
    const auto prefix = std::get<std::u16string>(rows_.get("CachedPart", symbol, "RefDes"));
    if (!prefix.empty() && prefix != library_refdes_prefix(std::get<std::u16string>(rows_.get("Part", placement, "RefDes"))))
        return false;
    if (variant.library_path && (Value{variant.library_path->first} != rows_.get("Part", placement, "LibPath") ||
        Value{variant.library_path->second} != rows_.get("Part", placement, "LibPath_Variable"))) return false;
    for (const auto name : {"Name", "Value", "PartName", "Manufacturer", "Datasheet", "Component_CategoryName"}) {
        const auto stored = rows_.get("CachedPart", symbol, name);
        if (stored != Value{u""} && stored != rows_.get("Part", placement, name)) return false;
    }
    if (!reconstructs_classification(symbol, placement)) return false;
    const auto copied_rows = [&](std::string_view collection, std::string_view kind, std::string_view type,
                                 std::initializer_list<std::string_view> fields) {
        return std::ranges::equal(members(symbol, collection, kind), members(placement, collection, kind),
            [&](Node a, Node b) { return std::ranges::all_of(fields, [&](std::string_view field) {
                return rows_.get(type, a, field) == rows_.get(type, b, field);
            }); });
    };
    const auto user_field = rows_.field("SymbolDrawing", "UserField");
    const auto group = rows_.field("SymbolDrawing", "GroupRef");
    const auto literal = [&](Node shape) {
        if (rows_.boolean("SymbolDrawing", shape, "MarkingGenerated") ||
                rows_.assembler().target_ordinal(shape, user_field)) return false;
        const auto value = rows_.assembler().get(shape, user_field);
        return value == Value{Null{}} || value == Value{std::int64_t{0}};
    };
    return copied_rows("UserFields", "UserField", "ComponentUserField", {"Name", "Value", "Type"}) &&
        std::ranges::none_of(members(symbol, "Pins", "Pin"), [&](Node pin) {
            return rows_.assembler().unresolved(pin, rows_.field("CachedPin", "GroupRef"));
        }) && std::ranges::equal(members(symbol, "Shapes", "Shape"), members(placement, "Shapes", "Shape"),
        [&](Node cached, Node placed) {
            if (rows_.assembler().unresolved(cached, group)) return false;
            if (rows_.integer("SymbolDrawing", cached, "Type") != 10) return true;
            // Instantiation copies literal text with the rest of the drawing.
            // Bound captions can replace the cached lines with a placed value.
            return literal(cached) && literal(placed) &&
                std::ranges::equal(members(cached, "TextLine", "pt"), members(placed, "TextLine", "pt"),
                    [&](Node a, Node b) { return rows_.get("TextLine", a, "Text") == rows_.get("TextLine", b, "Text"); });
        });
}

std::vector<bool> SchematicXmlLibrary::reconstructable_multipart_styles(std::size_t cache_count) {
    std::vector<bool> result(slot_starts_.size());
    if (multipart_placements_.empty()) return result;
    struct Package { std::vector<std::size_t> variants; bool allow_parts = true; };
    std::unordered_map<std::u16string, Package> packages;
    std::vector<std::vector<const Package*>> users(variants_.size());
    constexpr auto unused = std::numeric_limits<std::size_t>::max();
    std::vector<std::size_t> first_use(variants_.size(), unused);
    for (std::size_t position = 0; position < multipart_placements_.size(); ++position) {
        const auto [part, variant] = multipart_placements_[position];
        auto reference = std::get<std::u16string>(rows_.get("Part", part, "RefDes"));
        const auto named = !reference.empty();
        auto& package = packages[std::move(reference)];
        package.variants.push_back(variant);
        package.allow_parts &= named && rows_.boolean("Part", part, "AllowParts");
        users[variant].push_back(&package);
        if (first_use[variant] == unused) first_use[variant] = position;
    }
    for (auto& [reference, package] : packages) {
        (void)reference;
        std::ranges::sort(package.variants);
    }

    const auto active_end = slot_starts_[cache_count];
    const auto footprint_binding = [&](std::size_t index) -> const XmlCachedVariant& {
        const auto& variant = variants_[index];
        if (variant.pattern_style || !variant.pad_connections.empty()) return variant;
        const auto first = std::prev(std::ranges::upper_bound(slot_starts_, index));
        return variants_[*first];
    };
    for (auto slot = cache_count; slot < slot_starts_.size(); ++slot) {
        const auto first = slot_starts_[slot];
        const auto end = slot + 1 == slot_starts_.size() ? variants_.size() : slot_starts_[slot + 1];
        if (end - first < 2 || !variants_[first].pattern_style ||
                rows_.integer("CachedPart", variants_[first].part, "PartType") != 0) continue;
        std::vector<std::size_t> expected(end - first);
        std::iota(expected.begin(), expected.end(), first);
        std::unordered_set<std::u16string> names;
        std::optional<std::pair<std::int64_t, std::size_t>> preceding;
        const auto matches = [&](std::size_t index) {
            const auto& variant = variants_[index];
            const auto& use = placement_uses_[index];
            const auto type = rows_.integer("CachedPart", variant.part, "PartType");
            auto name = std::get<std::u16string>(rows_.get("CachedPart", variant.part, "PartName"));
            // The writer uses Common as the style default whenever one of
            // its placements uses Common. Show and Hide are explicit overrides.
            const auto numbers_recoverable = use.all_numbers_match ||
                (use.reconstructable && rows_.integer("CachedPart", variant.part, "ShowNumbers") == 0);
            if (first_use[index] == unused || !use.always_reconstructable || use.datasheet != DatasheetUse::recoverable ||
                    !numbers_recoverable || name.empty() || !names.insert(std::move(name)).second ||
                    (index != first && (variant.pattern_style || !variant.pad_connections.empty()))) return false;
            const auto order = std::pair{type, first_use[index]};
            if (preceding && *preceding >= order) return false;
            preceding = order;
            return true;
        };
        if (!std::ranges::all_of(expected, matches)) continue;

        std::unordered_set<const Package*> checked;
        const auto reconstructs = [&](const Package* package) {
            if (!checked.insert(package).second) return true;
            const auto supplemental = std::ranges::lower_bound(package->variants, active_end);
            if (!package->allow_parts || !std::ranges::equal(supplemental, package->variants.end(),
                    expected.begin(), expected.end())) return false;

            // Units that keep an active selection are outside this roster.
            // They still need distinct names and the same footprint binding.
            if (supplemental == package->variants.begin()) return true;
            auto unit_names = names;
            return std::ranges::all_of(package->variants.begin(), supplemental, [&](std::size_t index) {
                const auto part = variants_[index].part;
                const auto type = rows_.integer("CachedPart", part, "PartType");
                auto name = std::get<std::u16string>(rows_.get("CachedPart", part, "PartName"));
                const auto& binding = footprint_binding(index);
                return (type == 0 || type == 1) && !name.empty() && unit_names.insert(std::move(name)).second &&
                    binding.pattern_style == variants_[first].pattern_style &&
                    binding.pad_connections == variants_[first].pad_connections;
            });
        };
        result[slot] = std::ranges::all_of(expected, [&](std::size_t index) {
            return std::ranges::all_of(users[index], reconstructs);
        });
    }
    return result;
}

void SchematicXmlLibrary::consolidate_placement_datasheets(std::size_t cache_count) {
    if (cache_count >= slot_starts_.size()) return;
    // Styles after the active cache can carry links on behalf of placed
    // parts. Keep the link on the placements when every use agrees.
    for (auto index = slot_starts_[cache_count]; index < variants_.size(); ++index) {
        if (placement_uses_[index].datasheet != DatasheetUse::recoverable) continue;
        const auto part = variants_[index].part;
        if (rows_.get("CachedPart", part, "Datasheet") != Value{u""})
            rows_.update("CachedPart", part, {{"Datasheet", u""}});
    }
}

void SchematicXmlLibrary::separate_component_styles(std::size_t cache_count) {
    if (cache_count == slot_starts_.size()) return;
    const auto slots = rows_.child(cache_, "Slots").value();
    const auto records = rows_.children(slots, "Slot");
    const auto multipart = reconstructable_multipart_styles(cache_count);
    std::vector<Node> redundant;
    for (std::size_t slot = cache_count; slot < slot_starts_.size(); ++slot) {
        const auto first = slot_starts_[slot];
        const auto end = slot + 1 == slot_starts_.size() ? variants_.size() : slot_starts_[slot + 1];
        if (multipart[slot] || (end - first == 1 && placement_uses_[first].reconstructable &&
            placement_uses_[first].datasheet != DatasheetUse::independent)) redundant.push_back(records[slot]);
    }
    rows_.assembler().erase_closed_subtrees(redundant);
    if (records.size() - redundant.size() == cache_count) return;
    const auto styles = rows_.append("Slots", cache_, "ComponentStyles");
    rows_.assembler().move_collection_suffix(slots, styles, cache_count);
}

void SchematicXmlLibrary::finish_cache(std::size_t cache_count) {
    consolidate_placement_datasheets(cache_count);
    separate_component_styles(cache_count);
    const auto active_end = cache_count < slot_starts_.size() ? slot_starts_[cache_count] : variants_.size();
    // Installed cache entries use their measured body for selection. The
    // XML size attributes have already served as placement input.
    for (const auto& variant : std::span{variants_}.first(active_end)) {
        std::optional<geometry::Bounds> bounds;
        try {
            bounds = symbol_body_bounds(rows_, variant.part, "CachedPin");
        } catch (const std::invalid_argument&) {
            // An unmeasurable drawing can still be inspected and edited.
            continue;
        }
        const auto extent = [&](std::string_view field, double measured) {
            const auto saved = rows_.number("CachedPart", variant.part, field);
            // Unit conversion and measuring the body can reach adjacent doubles.
            // Keep the equivalent size that placements already inherited.
            return measured > 0. && saved > 0. && std::nextafter(measured, saved) == saved ? saved : measured;
        };
        rows_.update("CachedPart", variant.part, {{"Width", bounds ? extent("Width", bounds->width()) : 0.},
                                                {"Height", bounds ? extent("Height", bounds->height()) : 0.}});
    }
}

void SchematicXmlLibrary::bind_hierarchy(std::span<const Node> pages, const PlacedPartLookup& lookup) {
    for (const auto& variant : variants_) bind_imported_hierarchy_block(rows_, variant.part, true, pages, lookup);
}

void SchematicXmlLibrary::attach_footprint(const XmlCachedVariant& variant, bool secondary) {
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
        const auto type = rows_.integer("CachedPart", variant.part, "PartType");
        auto kind = UnattachedPattern::ordinary;
        if (type == 3 || type == 4) kind = UnattachedPattern::hierarchy;
        else if (secondary && (type == 0 || type == 1)) kind = UnattachedPattern::secondary;
        pattern = rows_.append_tree(unattached_pattern(kind, current_defaults_), variant.definition, "Pattern");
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
    for (std::size_t slot = 0; slot < slot_starts_.size(); ++slot) {
        const auto first = slot_starts_[slot];
        const auto end = slot + 1 == slot_starts_.size() ? variants_.size() : slot_starts_[slot + 1];
        for (auto index = first; index < end; ++index) attach_footprint(variants_[index], index != first);
    }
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
