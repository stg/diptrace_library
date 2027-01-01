#include "schematic_xml_encoder.hpp"
#include "schematic_xml_library.hpp"
#include "schematic_angles.hpp"
#include "schematic_output_records.hpp"
#include "xml_catalog_output.hpp"
#include "xml_footprint_output.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace diptrace::detail {
namespace {

#include "generated/symbol_xml_vocabulary.inc"
namespace alignment {
#include "generated/physical_xml_vocabulary.inc"
}

std::string component_name(std::size_t index) { return "CompType" + std::to_string(index); }
constexpr auto full_turn = 2. * std::numbers::pi;
constexpr auto quarter = full_turn / 4.;

enum class SymbolExtent { measured, comparison };

geometry::Point comparable_symbol_extent(const Record& symbol, bool protect_generated_markings,
                                         SymbolExtent purpose = SymbolExtent::measured) {
    const geometry::Point declared{symbol.number("Width"), symbol.number("Height")};
    if (protect_generated_markings && std::ranges::any_of(schematic_children(symbol, "Shapes", "Shape"), [](const Record& shape) {
            return shape.boolean("Enabled") && shape.boolean("MarkingGenerated") && shape.integer("Type") != 10;
        })) return declared;
    std::optional<geometry::Bounds> bounds;
    try {
        bounds = symbol_body_bounds(symbol);
    } catch (const std::invalid_argument&) {
        return declared;
    }
    if (!bounds) return declared;
    const auto extent = [purpose](double saved, double measured) {
        if (saved <= 0. || measured <= 0. || !std::isfinite(measured)) return saved;
        const auto binary = round_four_decimals(measured);
        // The placed size can come from the binary selection grid while
        // the cached size has been measured again on XML import.
        if (saved == binary || std::nextafter(saved, binary) == binary || std::nextafter(saved, measured) == measured) {
            // Rotating the same arc can change its measured bounds by a few
            // floating-point steps. Match derived sizes on the storage grid;
            // the rest of the definition still compares its written geometry.
            return purpose == SymbolExtent::comparison ? binary : measured;
        }
        return saved;
    };
    return {extent(declared.x, bounds->width()), extent(declared.y, bounds->height())};
}

geometry::Point cache_only_symbol_extent(const Record& symbol) {
    const auto measured = comparable_symbol_extent(symbol, true);
    const auto stable = [&](std::string_view field, double value) {
        const auto stored = symbol.number(field);
        return std::nextafter(value, stored) == stored ? stored : value;
    };
    return {stable("Width", measured.x), stable("Height", measured.y)};
}

// Restore local definition coordinates without trigonometric rounding.
geometry::Point definition_point(geometry::Point point, std::int64_t turns) {
    switch (turns) {
    case 1: return {-point.y, point.x};
    case 2: return {-point.x, -point.y};
    case 3: return {point.y, -point.x};
    default: return point;
    }
}

void reserve(std::unordered_set<std::int64_t>& keys, const Value& reference) {
    if (const auto key = xml_missing_key(reference); key && *key >= 0) keys.insert(*key);
}

bool same_component_classification(const Record& first, const Record& second) {
    if (first.get("Component_CategoryName") != second.get("Component_CategoryName") ||
            first.get("Component_CategoryIndex") != second.get("Component_CategoryIndex")) return false;
    return std::ranges::equal(schematic_children(first, "Component_CategoryTypes", "CategoryType"),
        schematic_children(second, "Component_CategoryTypes", "CategoryType"), [](const Record& a, const Record& b) {
            for (const auto name : {"Type", "SubType", "TypeIndex", "SubTypeIndex"})
                if (a.get(name) != b.get(name)) return false;
            return true;
        });
}

std::int64_t physical_pad(const Record& owner, std::string_view role, const XmlFootprintKeys& keys) {
    const auto selected = xml_selection(owner, role, keys.objects.front());
    if (selected < 0 && owner.target(role)) throw ReferenceError("DCHXML pad selection targets an omitted pad at " + owner.path());
    return selected;
}

class LibraryEncoder : private XmlFootprintOutput {
public:
    LibraryEncoder(xml::Writer& writer, int version, std::string_view declaration, const xml::OutputContext& options,
            const SchematicKeyPlan& keys, const SchematicOutputRecords& records, std::size_t pages)
        : XmlFootprintOutput({declaration, version >= 52, version >= 48,
            library_xml_physical_width(declaration, schematic_xml_input_families, schematic_xml_physical_width_since,
                schematic_xml_physical_width_since, "schematic", "dchxml")}, options, "dchxml", writer, version),
          keys_(keys), records_(records), pages_(pages), version_(version) {}

    void encode(const Record& design, const SchematicXmlOutputOptions& options, std::u16string_view project_dir) {
        const auto cache = design.child("CacheLib");
        const auto folders = schematic_children(cache, "Subfolders", "Folder");
        legacy_empty_folders_ = version_ == 46 && folders.empty();
        plan(cache, design, options.path_variables, project_dir);
        classifications(cache);
        share_patterns();
        share_cached_bindings();
        const auto first_generated = slots_.size();
        share_symbols();
        group_supplemental_variants(first_generated);
        plan_generated_placement_defaults(first_generated);
        envelope("DipTrace-ComponentLibrary");
        envelope("DipTrace-PatternLibrary");
        pad_styles();
        pattern_catalogue_.write(out);
        out.begin("Patterns");
        for (const auto index : unique_patterns_)
            footprint(index, patterns_[index].keys, xml_pattern_style_key(patterns_[index].style), &pattern_catalogue_);
        out.end();
        out.end();
        if (!folders.empty()) {
            out.begin("SubFolders");
            for (const auto& folder : folders) field(folder, "Item", "Name");
            out.end();
        }
        component_catalogue_.write(out);
        out.begin("Components");
        for (std::size_t index = 0; index < slots_.size(); ++index) {
            out.begin("Component");
            if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(index));
            out.attribute("ComponentStyle", component_name(index));
            const auto& variants = slots_[index];
            for (std::size_t variant = 0; variant < variants.size(); ++variant) {
                const auto& symbol = variants[variant];
                const auto* primary = index >= first_generated && variant > 0 && symbol.inherits_pattern &&
                    symbol.placed && variants.front().placed ? &variants.front().symbol : nullptr;
                std::optional<geometry::Point> extent;
                // Active cache bodies are remeasured on import. A placement
                // using this style can also inherit its declared dimensions.
                if (index < active_slots_ && !symbol.used_by_instance)
                    extent = cache_only_symbol_extent(symbol.symbol);
                write_symbol(symbol, variant == 0 ? &options : nullptr, project_dir, variant, primary, extent);
            }
            out.end();
        }
        out.end();
        out.end();
    }

    void write_instances(const SchematicXmlOutputOptions&, std::u16string_view project_dir);

private:
    using SourcePadKeys = SchematicSourcePadKeys;
    struct Physical {
        Record pattern;
        XmlFootprintKeys keys;
        std::size_t style = 0;
        SourcePadKeys inherited_pad_keys{};
    };
    struct Variant {
        Record symbol;
        std::optional<std::size_t> pattern;
        bool placed = false;
        std::int64_t turns = 0;
        Record placement_datasheet{};
        bool used_by_instance = false;
        bool inherits_pattern = false;
        std::int64_t generated_number_visibility = 0;
        bool shared_placement_value = true;
        bool shared_placement_datasheet = true;

        std::int64_t default_number_visibility() const {
            return placed ? generated_number_visibility : symbol.integer("ShowNumbers");
        }
    };
    struct Style { std::size_t slot, variant; };
    struct Instance { Variant definition; Style style{}; };
    enum class SymbolProjection { complete, placement_match };
    enum class PlacementFields { include, omit };
    struct PinPads {
        std::unordered_set<std::int64_t> unavailable;
        std::vector<std::size_t> assigned;
        bool unresolved = false;
    };

    std::optional<Record> replacement_pad(const Record& pattern, std::int64_t number) const {
        if (number <= 0) return {};
        const auto index = static_cast<std::size_t>(number);
        if (!records_.changed(pattern, "Pads")) {
            const auto pads = pattern.child("Pads");
            if (static_cast<std::uint64_t>(number) + 1 >= pads.child_count("Pad")) return {};
            return pads.child("Pad", index);
        }
        const auto pads = records_.children(pattern, "Pads", "Pad");
        if (static_cast<std::uint64_t>(number) + 1 >= pads.size()) return {};
        return pads[index];
    }

    void reserve_pins(PinPads& result, const Record& symbol, const Record& pattern,
                      const SourcePadKeys* inherited = nullptr) const {
        if (symbol.integer("PartType") != 0) return;
        for (const auto& pin : schematic_children(symbol, "Pins", "Pin")) {
            if (!pin.boolean("Enabled")) continue;
            const auto value = pin.get("Pad");
            if (const auto unavailable = xml_missing_key(value)) {
                result.unresolved = true;
                if (*unavailable >= 0) result.unavailable.insert(*unavailable);
            } else if (const auto replacement = keys_.replacement_pad_number(pin)) {
                if (const auto target = replacement_pad(pattern, *replacement)) result.assigned.push_back(target->ordinal());
                else if (*replacement >= 0) result.unavailable.insert(*replacement);
            } else if (const auto* target = std::get_if<Record>(&value)) {
                result.assigned.push_back(target->ordinal());
            } else {
                const auto number = pin.integer("Number");
                if (number < 0) continue;
                if (inherited) {
                    if (const auto found = inherited->find(number); found != inherited->end()) {
                        result.assigned.push_back(found->second);
                        continue;
                    }
                }
                result.unavailable.insert(number);
            }
        }
    }

    static bool has_attachment(const Record& pattern, const PinPads& pins, UnattachedPatternContext context) {
        return !pins.assigned.empty() || pins.unresolved || !is_unattached_schematic_pattern(pattern, context);
    }

    std::size_t physical(const Record& pattern, PinPads pins, XmlFootprintScope scope,
                         std::optional<std::u16string> model_path = {}, SourcePadKeys inherited = {}) {
        XmlFootprintKeys keys(pattern, std::move(pins.unavailable), scope, pins.assigned);
        const auto index = include_schematic(pattern, keys, std::move(model_path));
        patterns_.push_back({pattern, std::move(keys), 0, std::move(inherited)});
        return index;
    }

    std::optional<std::size_t> attachment(const Record& symbol, const Record& pattern,
                                          std::optional<std::u16string> model_path = {}) {
        PinPads pins;
        reserve_pins(pins, symbol, pattern);
        const auto context = symbol.integer("PartType") == 2 ? UnattachedPatternContext::net_port
            : UnattachedPatternContext::ordinary;
        if (!has_attachment(pattern, pins, context)) return std::nullopt;
        return physical(pattern, std::move(pins), XmlFootprintScope::schematic_symbol, std::move(model_path));
    }

    std::string pattern_signature(std::size_t index) {
        return capture([&] { footprint(index, patterns_[index].keys, std::string_view{}, &pattern_catalogue_); });
    }

    void classifications(const Record& cache) {
        const auto pattern_categories = cache.child_count("PatternCategories") ? cache.child("PatternCategories") : Record{};
        const bool declared_pattern_catalogue = pattern_categories.valid() && pattern_categories.child_count("Category");
        if (declared_pattern_catalogue) pattern_catalogue_.seed(pattern_categories);
        // An inline classification keeps its keys in the current editor.
        // Build a table for an authored catalogue or to allocate missing keys.
        if (version_ < 52 || declared_pattern_catalogue || std::ranges::any_of(patterns_, [&](const auto& item) {
                return pattern_catalogue_.requires_generated_keys(item.pattern);
            })) {
            for (const auto& pattern : patterns_) pattern_catalogue_.reserve(pattern.pattern);
            for (const auto& pattern : patterns_) pattern_catalogue_.include(pattern.pattern);
        }

        const auto component_categories = cache.child_count("Categories") ? cache.child("Categories") : Record{};
        const bool declared_component_catalogue = component_categories.valid() && component_categories.child_count("Category");
        // Current schematic XML can keep each cached and placed classification
        // inline, including named types with no assigned catalogue index.
        if (profile.current_fields && !declared_component_catalogue) return;
        if (declared_component_catalogue) component_catalogue_.seed(component_categories);
        for (const auto& slot : slots_)
            for (const auto& variant : slot) component_catalogue_.reserve(variant.symbol);
        for (const auto& instance : instances_) component_catalogue_.reserve(instance.definition.symbol);
        for (const auto& slot : slots_)
            for (const auto& variant : slot) component_catalogue_.include(variant.symbol);
        for (const auto& instance : instances_) component_catalogue_.include(instance.definition.symbol);
    }

    void share_patterns() {
        std::unordered_map<std::size_t, std::vector<std::size_t>> candidates;
        for (std::size_t index = 0; index < patterns_.size(); ++index) {
            const auto signature = pattern_signature(index);
            auto& bucket = candidates[std::hash<std::string_view>{}(signature)];
            const auto match = std::ranges::find_if(bucket, [&](auto prior) { return pattern_signature(prior) == signature; });
            if (match == bucket.end()) {
                patterns_[index].style = unique_patterns_.size();
                bucket.push_back(index);
                unique_patterns_.push_back(index);
            } else patterns_[index].style = patterns_[*match].style;
        }
    }

    std::string binding_signature(const Variant& definition) {
        return capture([&] {
            out.begin("Part");
            write_pattern_binding(definition);
            out.end();
        });
    }

    void share_cached_bindings() {
        for (auto& variants : slots_) {
            if (variants.size() < 2 || !variants.front().pattern) continue;
            const auto& primary = variants.front();
            const auto style = patterns_[*primary.pattern].style;
            std::optional<std::string> binding;
            for (auto& secondary : std::span{variants}.subspan(1)) {
                if (!secondary.pattern || secondary.inherits_pattern || patterns_[*secondary.pattern].style != style) continue;
                const auto type = secondary.symbol.integer("PartType");
                if (type != 0 && type != 1) continue;
                if (!binding) binding = binding_signature(primary);
                if (*binding == binding_signature(secondary)) {
                    // Keep the unit's own pad projection for writing its pins.
                    // An omitted attachment uses the primary style and pairs.
                    secondary.inherits_pattern = true;
                }
            }
        }
    }

    void share_symbols() {
        if (instances_.empty()) return;
        std::unordered_map<std::size_t, std::vector<Style>> candidates;
        std::unordered_map<std::size_t, std::vector<Style>> grouped;
        std::unordered_map<Record, geometry::Point, RecordHash> comparison_extents;
        const auto variant_at = [&](Style style) -> Variant& { return slots_[style.slot][style.variant]; };
        const auto signature = [&](const Variant& v, SymbolProjection mode = SymbolProjection::complete,
                                   bool include_datasheet = true, PlacementFields fields = PlacementFields::include) {
            std::optional<geometry::Point> extent;
            if (fields == PlacementFields::omit) {
                const auto [entry, added] = comparison_extents.try_emplace(v.symbol);
                if (added) entry->second = comparable_symbol_extent(v.symbol, v.placed, SymbolExtent::comparison);
                extent = entry->second;
            }
            // A placed unit acquires the primary footprint on import. Match
            // the effective geometry while keeping that link implicit in XML.
            return capture([&] { write_symbol(v, nullptr, {}, std::nullopt, nullptr, extent, mode, include_datasheet, fields, true); });
        };
        const auto hash = std::hash<std::string_view>{};
        const bool needs_groups = std::ranges::any_of(instances_, [&](const Instance& instance) {
            return has_grouped_pins(instance.definition);
        });
        for (std::size_t slot = 0; slot < slots_.size(); ++slot)
            for (std::size_t index = 0; index < slots_[slot].size(); ++index) {
                const Style style{slot, index};
                const auto& variant = variant_at(style);
                candidates[hash(signature(variant))].push_back(style);
                if (needs_groups && has_grouped_pins(variant))
                    grouped[hash(signature(variant, SymbolProjection::placement_match))].push_back(style);
            }
        std::optional<std::unordered_map<std::size_t, std::vector<Style>>> by_definition;
        const auto definition_signature = [&](const Variant& variant, bool include_datasheet = true) {
            return signature(variant, SymbolProjection::complete, include_datasheet && !profile.current_fields,
                             PlacementFields::omit);
        };
        const auto share_placement_fields = [&](const Variant& placement) -> std::optional<Style> {
            // XML writes placement overrides separately. Cached labels,
            // categories and library folders remain on the reusable style.
            if (!by_definition) {
                by_definition.emplace();
                for (std::size_t slot = 0; slot < slots_.size(); ++slot)
                    for (std::size_t index = 0; index < slots_[slot].size(); ++index) {
                        const Style style{slot, index};
                        (*by_definition)[hash(definition_signature(variant_at(style)))].push_back(style);
                    }
            }
            const auto projected = definition_signature(placement);
            const auto bucket = by_definition->find(hash(projected));
            if (bucket == by_definition->end()) return std::nullopt;
            const auto match = std::ranges::find_if(bucket->second, [&](Style style) {
                return definition_signature(variant_at(style)) == projected;
            });
            return match == bucket->second.end() ? std::nullopt : std::optional{*match};
        };
        std::optional<std::unordered_map<std::size_t, std::vector<Style>>> blank_datasheets;
        const auto share_placement_datasheet = [&](const Variant& placement) -> std::optional<Style> {
            if (profile.current_fields) return std::nullopt;
            const auto link = std::get<std::u16string>(placement.symbol.get("Datasheet", u""));
            if (link.empty()) return std::nullopt;
            if (!blank_datasheets) {
                blank_datasheets.emplace();
                for (auto slot = active_slots_; slot < slots_.size(); ++slot)
                    for (std::size_t index = 0; index < slots_[slot].size(); ++index) {
                        const auto& variant = slots_[slot][index];
                        if (!variant.placed && variant.symbol.get("Datasheet", u"") == Value{u""})
                            (*blank_datasheets)[hash(definition_signature(variant, false))]
                                .push_back({slot, index});
                    }
            }
            // Older XML revisions carry the placed datasheet in its style.
            // Reuse a compatible style outside the active cache when its
            // other placements can still resolve their original values.
            const auto projected = definition_signature(placement, false);
            const auto bucket = blank_datasheets->find(hash(projected));
            if (bucket == blank_datasheets->end()) return std::nullopt;
            for (const auto style : bucket->second) {
                auto& variant = variant_at(style);
                if (variant.used_by_instance &&
                    (!variant.placement_datasheet.valid() || variant.placement_datasheet.text("Datasheet") != link)) continue;
                if (definition_signature(variant, false) != projected) continue;
                const bool new_link = !variant.placement_datasheet.valid();
                variant.placement_datasheet = placement.symbol;
                if (new_link && by_definition)
                    (*by_definition)[hash(definition_signature(variant))].push_back(style);
                return style;
            }
            return std::nullopt;
        };
        for (auto& instance : instances_) {
            if (has_grouped_pins(instance.definition)) {
                // Cached group geometry and drawing assignments belong to the
                // definition. The placement carries the pin group ordinals.
                const auto projection = signature(instance.definition, SymbolProjection::placement_match);
                const auto bucket = grouped.find(hash(projection));
                std::optional<Style> selected;
                if (bucket != grouped.end()) {
                    for (const auto style : bucket->second) {
                        const auto& variant = variant_at(style);
                        if (signature(variant, SymbolProjection::placement_match) != projection) continue;
                        if (!selected) selected = style;
                        else if (signature(variant_at(*selected)) != signature(variant)) {
                            selected.reset();
                            break;
                        }
                    }
                }
                if (selected) {
                    instance.style = *selected;
                    variant_at(*selected).used_by_instance = true;
                    continue;
                }
                notices.add("placed-symbol-group", "DCHXML has no compatible cached group definition for this placement.",
                    instance.definition.symbol, "Pin numbers and electrical connections remain available.");
            }
            const auto contents = signature(instance.definition);
            auto& bucket = candidates[hash(contents)];
            // Existing ordered cache slots have priority over any later equal
            // definition. Hash equality only selects candidates.
            const auto match = std::ranges::find_if(bucket, [&](Style style) {
                return signature(slots_[style.slot][style.variant]) == contents;
            });
            if (match != bucket.end()) instance.style = *match;
            else if (const auto shared = share_placement_fields(instance.definition)) instance.style = *shared;
            else if (const auto shared = share_placement_datasheet(instance.definition)) instance.style = *shared;
            else {
                instance.style = {slots_.size(), 0};
                slots_.push_back({instance.definition});
                bucket.push_back(instance.style);
                if (by_definition)
                    (*by_definition)[hash(definition_signature(instance.definition))].push_back(instance.style);
            }
            variant_at(instance.style).used_by_instance = true;
        }
    }

    void plan(const Record& cache, const Record& design, const std::optional<PathVariables>& paths,
            std::u16string_view project_dir) {
        for (const auto& style : schematic_children(cache, "PadStyles", "PadStyle")) include_named_pad_style(style);
        for (const auto& pattern : schematic_children(cache, "Patterns", "Pattern")) {
            if (!schematic_children(pattern, "InternalConnections", "IntCon").empty())
                notices.add("pattern-internal-connections", "An unused DCHXML footprint has no symbol to hold its internal connections.",
                    pattern, "The source connections remain editable.");
            (void)physical(pattern, {}, XmlFootprintScope::schematic);
        }
        const auto links = schematic_children(design, "DesignCache_Links", "Link");
        const auto last = design.integer("DesignCache_Count");
        if (last < -1 || (last >= 0 && static_cast<std::uint64_t>(last) >= links.size()))
            throw ReferenceError("DCHXML cache count must identify the active link prefix");
        std::unordered_set<Record, RecordHash> included;
        for (std::int64_t index = 0; index <= last; ++index) {
            const auto& link = links[static_cast<std::size_t>(index)];
            const auto slot = link.target("Slot");
            if (!slot) throw ReferenceError("DCHXML active cache link requires an available slot");
            if (!included.insert(*slot).second)
                notices.add("cache-slot-alias", "DCHXML writes a repeated active cache slot as an independent entry.",
                    link, "The same definitions and pin assignments remain available in both entries.");
            append_slot(*slot);
        }
        active_slots_ = slots_.size();
        for (const auto& slot : schematic_children(cache, "Slots", "Slot"))
            if (!included.contains(slot)) append_slot(slot);
        for (const auto& style : schematic_children(cache, "ComponentStyles", "Slot")) append_slot(style);
        for (const auto& part : records_.children(design, "Components", "Part")) {
            const auto turn = quarter_turns(part.number("Angle"), 360.);
            const auto pattern = records_.footprint(part);
            std::optional<std::u16string> model_path;
            if (paths) {
                const auto model = pattern.child("Model3D");
                model_path = paths->select(model.text("Model3DFile_Variable"), model.text("Model3DFile"), project_dir);
            }
            instances_.push_back({{part, attachment(part, pattern, std::move(model_path)), true, turn}});
            if (part.number("Angle") != static_cast<double>(turn) * 90.)
                notices.add("schematic-angle-normalization", "DCHXML placement uses quarter turns.", part,
                    "The current angle remains editable.", Severity::info);
        }
    }

    void group_supplemental_variants(std::size_t first_generated) {
        if (slots_.size() == first_generated) return;
        struct Package {
            std::vector<std::size_t> placements;
            std::vector<std::size_t> styles;
            std::vector<std::size_t> rebuilt;
            std::int64_t identity = 0;
        };
        std::unordered_map<std::u16string, Package> packages;
        std::vector<std::vector<std::size_t>> users(slots_.size() - first_generated);
        for (std::size_t i = 0; i < instances_.size(); ++i) {
            const auto& instance = instances_[i];
            const auto reference = instance.definition.symbol.text("RefDes");
            if (!reference.empty()) packages[reference].placements.push_back(i);
            if (instance.style.slot >= first_generated) users[instance.style.slot - first_generated].push_back(i);
        }

        const auto variant = [&](std::size_t slot) -> Variant& { return slots_[slot].front(); };
        const auto type = [&](std::size_t slot) { return variant(slot).symbol.integer("PartType"); };
        const auto definition_at = [&](const Instance& instance) -> const Variant& {
            return slots_[instance.style.slot][instance.style.variant];
        };
        const auto complete_active_roster = [&](const Package& package) {
            if (!package.identity || package.styles.empty() || package.styles.size() == package.placements.size()) return false;
            const auto cached = std::ranges::find_if(package.placements, [&](std::size_t index) {
                return instances_[index].style.slot < active_slots_;
            });
            if (cached == package.placements.end()) return false;
            const auto active_slot = instances_[*cached].style.slot;
            const auto& active = slots_[active_slot];
            const auto& first = instances_[package.placements.front()].definition;
            if (active.size() != package.placements.size() || !first.pattern) return false;
            const auto binding = binding_signature(first);
            return std::ranges::all_of(package.placements, [&](std::size_t index) {
                const auto& instance = instances_[index];
                const auto& placed = instance.definition;
                const auto& selected = definition_at(instance);
                const auto slot = instance.style.slot;
                const auto name = placed.symbol.text("PartName");
                const auto kind = placed.symbol.integer("PartType");
                if (!placed.pattern || binding_signature(placed) != binding || binding_signature(selected) != binding)
                    return false;
                const auto matches_unit = [&](const Variant& candidate) {
                    return candidate.symbol.text("PartName") == name && candidate.symbol.integer("PartType") == kind;
                };
                if (!matches_unit(selected) || std::ranges::count_if(active, matches_unit) != 1) return false;
                if (slot < first_generated && (slot != active_slot ||
                        selected.symbol.child("Groups").child_count("pt"))) return false;
                // A placed unit cannot regenerate independently stored symbol
                // groups or authored text with a cached binding.
                return !has_grouped_pins(placed) && std::ranges::none_of(
                    schematic_children(placed.symbol, "Shapes", "Shape"), [](const Record& shape) {
                        return shape.boolean("Enabled") && !shape.boolean("MarkingGenerated") && shape.integer("Type") == 10;
                    });
            });
        };
        std::vector<const Package*> roster(instances_.size(), nullptr);
        std::vector<const Package*> complete_roster(instances_.size(), nullptr);
        for (auto& [reference, package] : packages) {
            (void)reference;
            if (package.placements.size() < 2) continue;
            std::unordered_set<std::u16string> names;
            const auto available = [&](std::size_t index) {
                const auto& instance = instances_[index];
                if (!instance.definition.symbol.boolean("AllowParts") ||
                        (instance.style.slot >= active_slots_ && instance.style.slot < first_generated)) return false;
                const auto& definition = definition_at(instance);
                const auto name = definition.symbol.text("PartName");
                const auto kind = definition.symbol.integer("PartType");
                return definition.pattern && (kind == 0 || kind == 1) && !name.empty() && names.insert(name).second;
            };
            if (!std::ranges::all_of(package.placements, available)) continue;
            for (const auto index : package.placements) {
                const auto slot = instances_[index].style.slot;
                if (slot >= first_generated) package.styles.push_back(slot);
            }
            std::ranges::sort(package.styles, {}, [&](std::size_t slot) { return std::pair{type(slot), slot}; });
            const auto identity = instances_[package.placements.front()].definition.symbol.integer("HiddenId");
            if (identity > 0 && std::ranges::all_of(package.placements, [&](std::size_t index) {
                return instances_[index].definition.symbol.integer("HiddenId") == identity;
            })) package.identity = identity;
            if (complete_active_roster(package)) {
                auto ordered = package.placements;
                std::ranges::stable_sort(ordered, {}, [&](std::size_t index) {
                    return instances_[index].definition.symbol.integer("PartType");
                });
                if (instances_[ordered.front()].definition.symbol.integer("PartType") == 0) {
                    package.rebuilt = std::move(ordered);
                    for (const auto index : package.placements) complete_roster[index] = &package;
                }
            }
            if (package.styles.size() < 2) continue;
            if (type(package.styles.front()) != 0) continue;
            // An active sibling keeps its existing cache selector. Its
            // footprint must still describe the same physical package.
            const auto binding = binding_signature(variant(package.styles.front()));
            if (!std::ranges::all_of(package.placements, [&](std::size_t index) {
                return binding_signature(definition_at(instances_[index])) == binding;
            })) continue;
            for (const auto index : package.placements) roster[index] = &package;
        }

        std::unordered_map<const Package*, std::string> complete_signatures;
        const auto rebuilt_signature = [&](const Package* package) -> const std::string& {
            const auto [entry, added] = complete_signatures.try_emplace(package);
            if (added) entry->second = capture([&] {
                out.begin("Component");
                for (const auto index : package->rebuilt) {
                    auto definition = instances_[index].definition;
                    // The placement explicitly carries Value and, on current
                    // profiles, Datasheet. Compare the remaining style data.
                    definition.shared_placement_value = false;
                    write_symbol(definition, nullptr, {}, std::nullopt, nullptr, std::nullopt, SymbolProjection::complete,
                        !profile.current_fields, PlacementFields::include, true);
                }
                out.end();
            });
            return entry->second;
        };
        const auto independent_use = [&](const Package& package, std::size_t index) {
            const auto& symbol = instances_[index].definition.symbol;
            const auto other = symbol.integer("HiddenId");
            return package.identity > 0 && other > 0 && other != package.identity &&
                symbol.text("RefDes") != instances_[package.placements.front()].definition.symbol.text("RefDes");
        };
        struct PackedRoster {
            const Package* package;
            std::vector<std::size_t> placements;
        };
        struct Packing {
            std::unordered_map<std::size_t, std::vector<std::vector<const Package*>>> complete;
            std::unordered_map<std::size_t, std::vector<PackedRoster>> packed;
            std::vector<bool> assigned_placements;
            std::size_t declarations = 0;
            bool uses_independent_partial_users = false;
        };
        const auto pack_rosters = [&](bool allow_partial_users) {
            Packing plan;
            plan.assigned_placements.resize(instances_.size());
            for (std::size_t index = 0; index < complete_roster.size(); ++index) {
                const auto* package = complete_roster[index];
                if (!package || index != package->placements.front() || plan.assigned_placements[index]) continue;
                const auto first = *std::ranges::min_element(package->styles);
                std::vector<const Package*> shared;
                for (const auto user : users[first - first_generated]) {
                    const auto* other = complete_roster[user];
                    if (!other || other->styles != package->styles) continue;
                    if (other != package && rebuilt_signature(other) != rebuilt_signature(package)) {
                        shared.clear();
                        break;
                    }
                    shared.push_back(other);
                }
                if (shared.empty()) continue;
                std::unordered_set<std::int64_t> identities;
                if (!std::ranges::all_of(shared, [&](const Package* owner) {
                    return identities.insert(owner->identity).second;
                })) continue;
                bool has_partial_users = false;
                const auto compatible = [&](std::size_t slot) {
                    const auto& selected = users[slot - first_generated];
                    if (!allow_partial_users && selected.size() != shared.size()) return false;
                    return std::ranges::all_of(selected, [&](std::size_t user) {
                        if (std::ranges::find(shared, complete_roster[user]) != shared.end()) return true;
                        has_partial_users = true;
                        return allow_partial_users && std::ranges::all_of(shared, [&](const Package* owner) {
                            return independent_use(*owner, user);
                        });
                    });
                };
                if (!std::ranges::all_of(package->styles, compatible)) continue;
                for (const auto* owner : shared)
                    for (const auto member : owner->rebuilt) plan.assigned_placements[member] = true;
                plan.complete[first].push_back(std::move(shared));
                ++plan.declarations;
                plan.uses_independent_partial_users |= has_partial_users;
            }
            for (std::size_t index = 0; index < roster.size(); ++index) {
                const auto* package = roster[index];
                if (!package || index != package->placements.front() || plan.assigned_placements[index]) continue;
                const auto& styles = package->styles;
                const auto first = *std::ranges::min_element(styles);
                bool has_partial_users = false;
                const auto compatible = [&](std::size_t slot) {
                    return std::ranges::all_of(users[slot - first_generated], [&](std::size_t user) {
                        const auto* other = roster[user];
                        if (other && (other->styles == styles || (package->identity > 0 &&
                                other->identity > 0 && other->identity != package->identity))) return true;
                        has_partial_users = true;
                        return allow_partial_users && independent_use(*package, user);
                    });
                };
                if (!std::ranges::all_of(styles, compatible)) continue;
                auto& at_slot = plan.packed[first];
                auto group = std::ranges::find_if(at_slot, [&](const PackedRoster& candidate) {
                    return candidate.package->styles == styles;
                });
                if (group == at_slot.end()) {
                    at_slot.push_back({package, {}});
                    group = std::prev(at_slot.end());
                    ++plan.declarations;
                }
                for (const auto user : package->placements) {
                    if (instances_[user].style.slot < first_generated) continue;
                    plan.assigned_placements[user] = true;
                    group->placements.push_back(user);
                }
                plan.uses_independent_partial_users |= has_partial_users;
            }
            plan.declarations += std::ranges::count_if(users, [&](const auto& placements) {
                return std::ranges::any_of(placements, [&](std::size_t index) {
                    return !plan.assigned_placements[index];
                });
            });
            return plan;
        };
        auto plan = pack_rosters(true);
        if (plan.uses_independent_partial_users) {
            // A separate selector for an incomplete package costs a
            // declaration. Prefer sharing only when it reduces the total.
            auto original = pack_rosters(false);
            if (original.declarations <= plan.declarations) plan = std::move(original);
        }
        if (plan.packed.empty() && plan.complete.empty()) return;

        std::vector<std::vector<Variant>> compacted;
        compacted.reserve(plan.declarations);
        std::vector<Style> replacement(users.size());
        std::vector<std::pair<std::size_t, Style>> placement_aliases;
        for (auto slot = first_generated; slot < slots_.size(); ++slot) {
            if (const auto at_slot = plan.complete.find(slot); at_slot != plan.complete.end()) {
                for (const auto& group : at_slot->second) {
                    const auto next = first_generated + compacted.size();
                    auto& parts = compacted.emplace_back();
                    const auto& rebuilt = group.front()->rebuilt;
                    parts.reserve(rebuilt.size());
                    for (const auto index : rebuilt) {
                        // Rebuild every unit from its placement. Cached labels
                        // and other independent defaults stay in the cache.
                        auto& definition = parts.emplace_back(instances_[index].definition);
                        definition.inherits_pattern = parts.size() > 1;
                    }
                    for (const auto* owner : group)
                        for (std::size_t part = 0; part < owner->rebuilt.size(); ++part)
                            placement_aliases.emplace_back(owner->rebuilt[part], Style{next, part});
                }
            }
            if (const auto at_slot = plan.packed.find(slot); at_slot != plan.packed.end()) {
                for (const auto& group : at_slot->second) {
                    // Order by the first placement using this roster. A
                    // shared unit may have appeared earlier in another one.
                    std::unordered_map<std::size_t, std::size_t> first_use;
                    for (const auto index : group.placements) {
                        const auto slot = instances_[index].style.slot;
                        const auto [use, inserted] = first_use.try_emplace(slot, index);
                        if (!inserted) use->second = std::min(use->second, index);
                    }
                    auto styles = group.package->styles;
                    std::ranges::sort(styles, {}, [&](std::size_t member) {
                        return std::pair{type(member), first_use.at(member)};
                    });
                    const auto next = first_generated + compacted.size();
                    auto& parts = compacted.emplace_back();
                    parts.reserve(styles.size());
                    for (const auto member : styles) {
                        // A shared unit's first placement may belong to another
                        // package with a different label or default value.
                        auto& definition = parts.emplace_back(instances_[first_use.at(member)].definition);
                        definition.inherits_pattern = parts.size() > 1;
                    }
                    for (const auto index : group.placements) {
                        const auto member = std::ranges::find(styles, instances_[index].style.slot);
                        placement_aliases.emplace_back(index, Style{next, static_cast<std::size_t>(member - styles.begin())});
                    }
                }
            }
            const auto source = slot - first_generated;
            if (std::ranges::any_of(users[source], [&](std::size_t index) {
                return !plan.assigned_placements[index];
            })) {
                replacement[source] = {first_generated + compacted.size(), 0};
                compacted.push_back(std::move(slots_[slot]));
            }
        }
        slots_.resize(first_generated);
        slots_.insert(slots_.end(), std::make_move_iterator(compacted.begin()), std::make_move_iterator(compacted.end()));
        for (auto& instance : instances_)
            if (instance.style.slot >= first_generated) instance.style = replacement[instance.style.slot - first_generated];
        for (const auto& [index, style] : placement_aliases) instances_[index].style = style;
    }

    void plan_generated_placement_defaults(std::size_t first_generated) {
        // Use Common as a reproducible style default whenever a placement
        // uses it. Show and Hide remain explicit placement overrides.
        for (auto slot = first_generated; slot < slots_.size(); ++slot)
            for (auto& variant : slots_[slot])
                variant.generated_number_visibility = variant.symbol.integer("ShowNumbers");
        for (const auto& instance : instances_) {
            if (instance.style.slot < first_generated) continue;
            auto& variant = slots_[instance.style.slot][instance.style.variant];
            if (instance.definition.symbol.integer("ShowNumbers") == 0)
                variant.generated_number_visibility = 0;
            if (variant.shared_placement_value && variant.symbol.text("Value") != instance.definition.symbol.text("Value"))
                variant.shared_placement_value = false;
            if (profile.current_fields && variant.shared_placement_datasheet &&
                    variant.symbol.text("Datasheet") != instance.definition.symbol.text("Datasheet"))
                variant.shared_placement_datasheet = false;
        }
    }

    void append_slot(const Record& slot) {
        if ((!profile.current_fields || !slot.child_count("Definition")) &&
                (!slot.text("LibPath").empty() || !std::get<std::u16string>(slot.get("VariablePath", u"")).empty()))
            notices.add("cache-slot-path", "DCHXML omits cached file paths.", slot, "The source paths remain editable.");
        if (slot.get("Model3DFile_Variable", u"") != Value{u""})
            notices.add("unattached-model-path", "DCHXML omits a path without an owning 3D definition.", slot,
                "Physical definitions keep their own model paths.");
        struct AttachmentPlan {
            Record symbol;
            Record pattern;
            PinPads pins{};
            bool attached = false;
            bool inherits = false;
        };
        auto& variants = slots_.emplace_back();
        const auto definitions = slot.children("Definition");
        std::vector<AttachmentPlan> attachments;
        attachments.reserve(definitions.size());
        std::optional<SourcePadKeys> inherited_keys;
        for (const auto& definition : definitions) {
            const auto symbol = definition.child("Part");
            const auto pattern = definition.child("Pattern");
            auto& current = attachments.emplace_back(AttachmentPlan{symbol, pattern});
            reserve_pins(current.pins, symbol, pattern);
            const auto part_type = symbol.integer("PartType");
            auto& primary = attachments.front();
            const bool can_inherit = attachments.size() > 1 && (part_type == 0 || part_type == 1)
                && primary.attached && !is_unattached_schematic_pattern(primary.pattern);
            const auto context = can_inherit ? UnattachedPatternContext::secondary
                : part_type == 2 ? UnattachedPatternContext::net_port : UnattachedPatternContext::ordinary;
            current.attached = has_attachment(pattern, current.pins, context);
            if (current.attached || !can_inherit) continue;
            current.inherits = true;
            if (part_type != 0) continue;
            if (!inherited_keys)
                inherited_keys.emplace(schematic_source_pad_keys(primary.pattern.child("Pads").children("Pad")));
            reserve_pins(primary.pins, symbol, primary.pattern, &*inherited_keys);
        }
        variants.reserve(attachments.size());
        for (auto& current : attachments) {
            std::optional<std::size_t> index;
            if (current.inherits) index = variants.front().pattern;
            else if (current.attached) {
                auto keys = &current == &attachments.front() && inherited_keys ? std::move(*inherited_keys) : SourcePadKeys{};
                index = physical(current.pattern, std::move(current.pins), XmlFootprintScope::schematic_symbol,
                    {}, std::move(keys));
            }
            variants.push_back({.symbol = current.symbol, .pattern = index, .inherits_pattern = current.inherits});
        }
    }

    void envelope(std::string_view type) {
        out.begin("Library");
        out.attribute("Type", type);
        out.attribute("Version", profile.version);
        out.attribute("Units", unit_name(scale.unit()));
    }

    void optional_text(const Record& row, std::string_view name, std::string_view field_name = {}) {
        const auto key = field_name.empty() ? name : field_name;
        if (row.has(key) && !row.text(key).empty()) field(row, name, key);
    }

    std::int64_t pin_group(const Record& row, const Variant& definition) {
        if (definition.placed) return row.integer("Group");
        const auto group = row.target("GroupRef");
        return group && group->boolean("Enabled") ? static_cast<std::int64_t>(group->ordinal()) : -1;
    }

    bool has_grouped_pins(const Variant& definition) {
        return std::ranges::any_of(schematic_children(definition.symbol, "Pins", "Pin"),
            [&](const Record& pin) { return pin.boolean("Enabled") && pin_group(pin, definition) >= 0; });
    }

    void local_group(const Record& row, std::span<const std::int64_t> groups, bool ignore_empty_group_zero) {
        const auto key = xml_selection(row, "GroupRef", groups);
        if (key >= 0 && !(ignore_empty_group_zero && key == 0)) out.attribute("Group", key);
    }

    std::int64_t selected_pad_key(const Record& row, const Physical& physical, std::size_t ordinal) const {
        if (const auto key = physical.keys.omitted_pad(ordinal)) {
            notices.add("inactive-pad-assignment", "DCHXML keeps the pin assignment as a pad key with no target.",
                row, "The source pad and assignment remain editable.");
            return *key;
        }
        const auto key = physical.keys.objects.front().at(ordinal);
        if (key < 0) throw ReferenceError("DCHXML pad selection targets an omitted pad at " + row.path());
        return key;
    }

    std::int64_t pad_key(const Record& row, const Variant& definition, std::int64_t type) const {
        if (type == 4) return output_pin_number(row, keys_);
        const auto* physical = definition.pattern ? &patterns_[*definition.pattern] : nullptr;
        const auto unavailable_key = [&](std::int64_t key) {
            return physical && type == 0 ? unavailable_pad_selection(row, physical->keys, key) : key;
        };
        const auto pad = row.get("Pad");
        if (const auto unavailable = xml_missing_key(pad)) return unavailable_key(*unavailable);
        if (const auto replacement = keys_.replacement_pad_number(row)) {
            if (physical)
                if (const auto target = replacement_pad(physical->pattern, *replacement))
                    return selected_pad_key(row, *physical, target->ordinal());
            return unavailable_key(*replacement);
        }
        if (const auto* target = std::get_if<Record>(&pad)) {
            if (!physical) throw ReferenceError("DCHXML pad selection has no attached footprint at " + row.path());
            return selected_pad_key(row, *physical, target->ordinal());
        }
        const auto number = row.integer("Number");
        if (definition.inherits_pattern && physical && type == 0) {
            const auto found = physical->inherited_pad_keys.find(number);
            if (found != physical->inherited_pad_keys.end()) return selected_pad_key(row, *physical, found->second);
        }
        return unavailable_key(number);
    }

    void pin(const Record& row, const Variant& definition, std::int64_t type, std::span<const std::int64_t> groups,
            SymbolProjection projection, bool ignore_empty_group_zero, std::size_t index) {
        out.begin("Pin");
        if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(index));
        point(definition_point({row.number("X"), row.number("Y")}, definition.turns));
        attr(row, "Locked");
        out.attribute("Type", xml_label(row.integer("Type"), pin_types));
        out.attribute("ElectricType", xml_label(row.integer("ElectricType"), electric_types));
        auto turn = row.integer("Orientation");
        if (definition.placed) turn = ((turn % 4) + 4 + definition.turns) % 4;
        out.attribute("Orientation", turn >= 0 && turn < 4 ? turn * 90 : turn);
        const auto key = pad_key(row, definition, type);
        out.attribute("PadId", key);
        out.attribute("Length", scale.from_shared(row.number("Length")));
        attr(row, "ShowName");
        point({row.number("PinNumXShift"), row.number("PinNumYShift")}, "NumXShift", "NumYShift");
        point({row.number("PinNameXShift"), row.number("PinNameYShift")}, "NameXShift", "NameYShift");
        out.attribute("SignalDelay", optional_number(row, "SignalDelay", 0.));
        attr(row, "NumOrientation", "PinNumRotate");
        attr(row, "NameOrientation", "PinNameRotate");
        if (projection == SymbolProjection::placement_match) {
            const auto group = pin_group(row, definition);
            if (group >= 0) out.attribute("Group", group);
        } else if (!definition.placed) local_group(row, groups, ignore_empty_group_zero);
        optional_text(row, "SpiceSignal", "ModelSig");
        optional_text(row, "Name");
        if (const auto repaired = keys_.repaired_connector(row); type == 4 && repaired)
            field("PadNumber", repaired->text("RefDes"));
        else {
            auto label = row.has("StringNumber") ? row.text("StringNumber") : std::u16string{};
            if (type == 0 && definition.pattern && !label.empty()) {
                const auto& physical = patterns_[*definition.pattern];
                const auto selection = row.get("Pad");
                const auto* target = std::get_if<Record>(&selection);
                const auto& pad_keys = physical.keys.objects.front();
                const auto pads = physical.pattern.child("Pads");
                const bool selects_target = target && key >= 0 &&
                    target->parent() == pads && pad_keys.at(target->ordinal()) == key;
                const bool unassigned = !selects_target && (key < 0 || std::ranges::find(pad_keys, key) == pad_keys.end());
                if (unassigned || (selects_target && target->text("StringNumber") != label)) {
                    auto live_pads = pads.children("Pad");
                    std::erase_if(live_pads, [&](const Record& pad) { return pad_keys[pad.ordinal()] < 0; });
                    label = project_schematic_pin_label(row, std::move(label), unassigned ? nullptr : target, live_pads, notices);
                }
            }
            if (!label.empty()) field("PadNumber", label);
        }
        out.begin("NameFont");
        const auto size = row.number("NameFontSize");
        const auto mono = optional_boolean(row, "NameFontMono", false);
        font_size(size, mono, "Size");
        out.attribute("Width", stroke(row.number("NameFontWidth")));
        attr(row, "Scale", "NameFontScale");
        out.end();
        out.end();
        if (!profile.current_fields && size != round_integral(size))
            notices.add("fractional-font-size", "This DCHXML revision stores an integral pin font size.", row,
                "The current size remains available in the model.");
        if (!profile.current_fields && mono)
            notices.add("monospaced-font", "This DCHXML revision omits the pin's monospaced font choice.", row,
                "The current font choice remains available in the model.");
    }

    void drawing(const Record& row, const Variant& definition, std::span<const std::int64_t> groups,
            SymbolProjection projection, bool ignore_empty_group_zero, std::size_t index) {
        const auto type = row.integer("Type");
        out.begin("Shape");
        if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(index));
        out.attribute("Type", xml_label(type, drawing_types));
        if (!profile.current_fields || row.boolean("Locked")) attr(row, "Locked");
        if (projection == SymbolProjection::complete) local_group(row, groups, ignore_empty_group_zero);
        if (type == 10) {
            attr(row, "FontVector", "VectorFont");
            font_size(row.number("FontSize"), optional_boolean(row, "FontMono", false));
            out.attribute("FontWidth", stroke(row.number("FontWidth")));
            for (const auto name : {"FontScale", "FontColor", "LineSpacing"}) attr(row, name);
            out.attribute("TextShow", xml_label(row.integer("FontType"), text_show));
            const auto angle = row.number("TextAngle");
            const auto turns = quarter_turns(angle, full_turn);
            const auto normalized = static_cast<double>(turns) * quarter;
            out.attribute("Angle", static_cast<double>((turns + 4 - definition.turns) % 4) * quarter);
            if (angle != normalized) notices.add("schematic-angle-normalization", "DCHXML symbol text uses quarter turns.",
                row, "The current angle remains editable.", Severity::info);
            if (!row.text("FontName").empty()) attr(row, "FontName");
            out.attribute("HorzAlign", xml_label(row.integer("TextHorz"), alignment::horz, alignment::horz[2]));
            out.attribute("VertAlign", xml_label(row.integer("TextVert"), alignment::vert, alignment::vert[2]));
            out.attribute("TextAlign", xml_label(row.integer("TextAlign"), alignment::horz, alignment::horz[2]));
            report_font_projection(notices, row, profile.current_fields, profile.current_fields);
            const auto lines = schematic_children(row, "TextLine", "pt");
            if (!lines.empty()) {
                out.begin(version_ >= 47 ? "TextLines" : "Lines");
                for (const auto& line : lines) field(line, version_ >= 47 ? "TextLine" : "Item", "Text");
                out.end();
            }
        } else out.attribute("LineWidth", scale.from_shared(row.number("PenWidth")));
        const auto points = schematic_children(row, "Points_New", "pt");
        if (!points.empty()) {
            out.begin("Points");
            const auto position = [&](std::size_t index) {
                return definition_point({points[index].number("X"), points[index].number("Y")}, definition.turns);
            };
            const auto emit = [&](geometry::Point vertex) {
                out.begin(version_ >= 47 ? "Point" : "Item");
                point(vertex);
                out.end();
            };
            if (definition.turns && points.size() == 2 && type >= 4 && type <= 7) {
                const auto a = position(0), b = position(1);
                emit({std::min(a.x, b.x), std::min(a.y, b.y)});
                emit({std::max(a.x, b.x), std::max(a.y, b.y)});
            } else for (std::size_t i = 0; i < points.size(); ++i) emit(position(i));
            out.end();
        }
        out.end();
        if (!definition.placed && (row.boolean("MarkingGenerated") || optional_boolean(row, "ShowPart", false)))
            notices.add("cached-drawing-flags", "DCHXML omits cached drawing generation and suffix flags.", row,
                "The drawing's text and geometry remain available.");
    }

    void spice(const Record& symbol) {
        out.begin("SpiceModel");
        out.attribute("Type", xml_label(symbol.integer("ModelType"), spice_types));
        optional_text(symbol, "Model", "ModelString");
        const auto lines = schematic_children(symbol, "ModelBody", "Line");
        if (!lines.empty()) {
            out.begin("Details");
            for (const auto& line : lines) field(line, "Item", "Text");
            out.end();
        }
        out.end();
    }

    void supplier(const Record& symbol) {
        if (!symbol.child_count("Suppliers")) return;
        const auto row = symbol.child("Suppliers");
        report_supplier_omissions(notices, row);
        constexpr std::string_view fields[]{"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"};
        if (std::ranges::none_of(fields, [&](const auto name) { return row.has(name) && !row.text(name).empty(); })) return;
        out.begin("Suppliers");
        for (const auto name : fields) optional_text(row, name);
        out.end();
    }

    void write_symbol(const Variant& variant, const SchematicXmlOutputOptions* options = nullptr,
            std::u16string_view project_dir = {}, std::optional<std::size_t> index = {},
            const Record* package_primary = nullptr, std::optional<geometry::Point> extent = {},
            SymbolProjection projection = SymbolProjection::complete,
            bool include_datasheet = true, PlacementFields fields = PlacementFields::include,
            bool include_inherited_pattern = false) {
        const auto& symbol = variant.symbol;
        const auto type = symbol.integer("PartType");
        if (!variant.placed) {
            const auto validation = std::get<Tuple>(symbol.get("Verification"));
            if (std::ranges::any_of(validation, [](const auto& value) { return std::get<bool>(value); }))
                notices.add("symbol-verification", "DCHXML omits saved verification states.", symbol, "Verification can be repeated in the editor.");
        }
        if (!symbol.boolean("Enabled"))
            notices.add("inactive-library-state", "DCHXML imports a cached symbol as active.", symbol,
                "Definition content remains available in the output.");
        out.begin("Part");
        if (profile.current_fields && index) out.attribute("Id", static_cast<std::int64_t>(*index));
        if (fields == PlacementFields::include) {
            const auto designator = variant.placed ? library_refdes_prefix(symbol.text("RefDes")) : symbol.text("RefDes");
            if (!designator.empty() && (!package_primary || designator != library_refdes_prefix(package_primary->text("RefDes"))))
                out.attribute("RefDes", designator);
        }
        out.attribute("PartType", xml_label(type, part_types));
        if (fields == PlacementFields::include) {
            const auto visibility = projection == SymbolProjection::placement_match
                ? symbol.integer("ShowNumbers") : variant.default_number_visibility();
            if (visibility > 0) out.attribute("ShowNumbers", xml_label(visibility, show));
        }
        out.attribute("Type", xml_label(symbol.integer("Type"), symbol_types));
        out.attribute("Int1", output_hierarchy_page(symbol, keys_, pages_, "DCHXML"));
        attr(symbol, "Int2", "Number2");
        const bool swap_axes = variant.turns % 2 != 0;
        const auto size = extent.value_or(geometry::Point{symbol.number("Width"), symbol.number("Height")});
        out.attribute("Width", scale.from_shared(swap_axes ? size.y : size.x));
        out.attribute("Height", scale.from_shared(swap_axes ? size.x : size.y));
        attr(symbol, "LockTypeChange", "LockProperties");
        if (fields == PlacementFields::include && !variant.placed) {
            const auto folder = symbol.integer("SubfolderIndex");
            if (legacy_empty_folders_ && folder == 0)
                notices.add("schematic-xml-empty-subfolder-index", "Legacy DCHXML omits the zero selector for an empty subfolder list.",
                    symbol, "The symbol has no selected subfolder.", Severity::info);
            else if (folder >= 0) attr(symbol, "SubFolderIndex", "SubfolderIndex");
        }
        if (fields == PlacementFields::include && (!package_primary || symbol.text("Name") != package_primary->text("Name")))
            optional_text(symbol, "Name");
        field(symbol, "PartName");
        if (fields == PlacementFields::include && variant.shared_placement_value) optional_text(symbol, "Value");
        out.begin("Origin");
        point(definition_point({symbol.number("Origin_X"), symbol.number("Origin_Y")}, variant.turns));
        out.end();
        if (include_datasheet && variant.shared_placement_datasheet)
            optional_text(variant.placement_datasheet.valid() ? variant.placement_datasheet : symbol, "Datasheet");
        spice(symbol);
        if (fields == PlacementFields::include || !profile.current_fields) optional_text(symbol, "Manufacturer");
        if (fields == PlacementFields::include &&
                (profile.current_fields || !package_primary || !same_component_classification(symbol, *package_primary)))
            component_catalogue_.reference(out, symbol);
        supplier(symbol);
        if (options && profile.current_fields && !variant.placed) {
            const auto slot = symbol.parent().value().parent().value();
            const auto actual = slot.text("LibPath");
            auto variable = std::get<std::u16string>(slot.get("VariablePath", u""));
            if (options->path_variables) variable = options->path_variables->select(variable, actual, project_dir);
            if (variable.find_first_not_of(u' ') == variable.npos) variable = actual;
            if (!actual.empty() || !variable.empty()) {
                out.begin("LibPath");
                field("Path", actual);
                field("Var", variable);
                out.end();
            }
        }

        const auto pins = schematic_children(symbol, "Pins", "Pin");
        const auto shapes = schematic_children(symbol, "Shapes", "Shape");
        const auto groups = variant.placed || projection == SymbolProjection::placement_match ? std::vector<Record>{}
            : schematic_children(symbol, "Groups", "pt");
        std::unordered_set<std::int64_t> reserved;
        if (!groups.empty()) {
            for (const auto& row : pins) reserve(reserved, row.get("GroupRef"));
            for (const auto& row : shapes) reserve(reserved, row.get("GroupRef"));
        }
        auto group_keys = xml_keys(groups.size(), 0, reserved);
        for (const auto& row : groups) if (!row.boolean("Enabled")) group_keys[row.ordinal()] = -1;
        // A saved zero with no group table resolves to no placement group.
        // Keep the original selector when writing the definition itself.
        const bool ignore_empty_group_zero = fields == PlacementFields::omit && !variant.placed && groups.empty();
        const auto omitted = [&](const Record& row) {
            if (empty_schematic_symbol_drawing(row))
                notices.add("inactive-empty-drawings", "Empty inactive drawing slots are omitted.", row,
                    "No drawing, text or association is lost.", Severity::info);
            else
                notices.add("inactive-library-records", "DCHXML omits an inactive symbol member.", row,
                    "The source member remains editable.");
        };
        out.begin("Pins");
        std::size_t pin_index = 0;
        for (const auto& row : pins) {
            if (row.boolean("Enabled")) pin(row, variant, type, group_keys, projection, ignore_empty_group_zero, pin_index++);
            else if (!variant.placed) omitted(row);
        }
        out.end();
        out.begin("Shapes");
        std::size_t drawing_index = 0;
        for (const auto& row : shapes) {
            if (row.boolean("Enabled") && (!variant.placed || !row.boolean("MarkingGenerated")))
                drawing(row, variant, group_keys, projection, ignore_empty_group_zero, drawing_index++);
            else if (!variant.placed) omitted(row);
        }
        out.end();
        if (!groups.empty()) {
            out.begin("Groups");
            for (const auto& group : groups) if (group.boolean("Enabled")) {
                out.begin("Item");
                out.attribute("Id", group_keys[group.ordinal()]);
                point({group.number("X"), group.number("Y")});
                out.end();
            }
            out.end();
        }
        if (fields == PlacementFields::include) user_fields(symbol);
        if (variant.pattern && (!variant.inherits_pattern || include_inherited_pattern)) write_pattern_binding(variant);
        out.end();
    }

    void write_pattern_binding(const Variant& variant) {
        const auto& physical = patterns_[*variant.pattern];
        out.begin("Pattern");
        out.attribute("Style", xml_pattern_style_key(physical.style));
        out.end();
        const auto connections = schematic_children(physical.pattern, "InternalConnections", "IntCon");
        if (!connections.empty()) {
            out.begin("InternalConnections");
            for (const auto& pair : connections) {
                const auto key = [&](std::string_view role, std::string_view ordinal) {
                    const auto value = pair.get(role);
                    if (std::holds_alternative<Record>(value)) return physical_pad(pair, role, physical.keys);
                    return unavailable_pad_selection(pair, physical.keys, xml_missing_key(value).value_or(pair.integer(ordinal)));
                };
                out.begin("IntCon");
                out.attribute("X", key("Pad1", "X"));
                out.attribute("Y", key("Pad2", "Y"));
                out.end();
            }
            out.end();
        }
    }

    void placement_marking(const Record&, std::span<const Value>, bool show_part);
    void placement_fields(const Record&);
    void placement(const Instance&, const SchematicXmlOutputOptions&, std::u16string_view project_dir);

    const SchematicKeyPlan& keys_;
    const SchematicOutputRecords& records_;
    std::size_t pages_;
    int version_;
    bool legacy_empty_folders_ = false;
    std::vector<Physical> patterns_;
    XmlCatalogueOutput component_catalogue_{false}, pattern_catalogue_{true};
    std::vector<std::vector<Variant>> slots_;
    std::size_t active_slots_ = 0;
    std::vector<std::size_t> unique_patterns_;
    std::vector<Instance> instances_;
};

void LibraryEncoder::placement_marking(const Record& source, std::span<const Value> values, bool show_part) {
    constexpr std::string_view align[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};
    if (values.size() != (show_part ? 8 : 7)) throw std::invalid_argument("invalid DCHXML placed marking");
    std::size_t index = 0;
    const auto mode = [&] { return std::get<std::int64_t>(values[index++]); };
    const auto number = [&](std::size_t i) {
        if (const auto* integer = std::get_if<std::int64_t>(&values[i])) return static_cast<double>(*integer);
        return std::get<double>(values[i]);
    };
    out.attribute("Show", xml_label(mode(), show));
    if (show_part) out.attribute("ShowPart", xml_label(mode(), show));
    out.attribute("Align", xml_label(mode(), align));
    out.attribute("Horz", xml_label(mode(), alignment::horz, alignment::horz[2]));
    out.attribute("Vert", xml_label(mode(), alignment::vert, alignment::vert[2]));
    point({number(index), number(index + 1)});
    const auto angle = number(index + 2);
    const auto normalized = static_cast<double>(quarter_turns(angle, full_turn)) * quarter;
    out.attribute("Angle", normalized);
    if (angle != normalized)
        notices.add("schematic-angle-normalization", "DCHXML marking angles use quarter turns.", source,
            "The current angle remains editable.", Severity::info);
}

void LibraryEncoder::placement_fields(const Record& owner) {
    for (const std::string_view name : {"RefDes", "Name", "Value", "Manufacturer", "Datasheet"}) {
        out.begin(std::string(name) + "Marking");
        const auto values = std::get<Tuple>(owner.get("Show" + std::string(name)));
        placement_marking(owner, values, name == "RefDes" || name == "Name");
        out.end();
    }
    const auto users = schematic_children(owner, "UserFields", "UserField");
    if (users.empty()) return;
    constexpr std::string_view types[]{"Text", "Link"};
    out.begin("AddFields");
    for (const auto& user : users) {
        out.begin("AddField");
        out.attribute("Type", xml_label(user.integer("Type"), types));
        const Tuple values{user.get("Show"), user.get("Align"), user.get("Horz"), user.get("Vert"),
            user.get("X"), user.get("Y"), user.get("Angle")};
        placement_marking(user, values, false);
        field("Name", placed_user_field_name(user));
        field(user, "Text", "Value");
        out.end();
    }
    out.end();
}

void LibraryEncoder::placement(const Instance& instance, const SchematicXmlOutputOptions& options,
        std::u16string_view project_dir) {
    const auto& part = instance.definition.symbol;
    const auto& style = slots_[instance.style.slot][instance.style.variant];
    if (part.child_count("Suppliers")) report_supplier_omissions(notices, part.child("Suppliers"));
    const auto flag = [&](std::string_view name) { if (part.boolean(name)) out.attribute(name, true); };
    for (const std::string_view field_name : {"BaseName", "BaseRefDes"}) {
        const auto base = part.text(field_name);
        const bool name = field_name == "BaseName";
        if (base.empty() || (name && profile.current_fields)) continue;
        const auto current = part.text(name ? "Name" : "RefDes");
        const bool derived = base == current || (!name && base == library_refdes_prefix(current));
        notices.add(name ? "component-base-name" : "component-base-reference",
            "This DCHXML revision omits the placed component's base label.", part,
            "Its current label and definition remain available.", derived ? Severity::info : Severity::warning);
    }
    out.begin("Part");
    out.attribute("Id", keys_.parts.at(part));
    attr(part, "UpdateId", "HiddenId");
    if (part.integer("PartType") == 4) out.attribute("BlockId", output_page_hidden_id(part, keys_));
    out.attribute("ComponentStyle", component_name(instance.style.slot));
    out.attribute("ComponentPart", static_cast<std::int64_t>(instance.style.variant));
    attr(part, "AllowParts");
    attr(part, "PartNumber");
    if (const auto sheet = part.target("Sheet")) out.attribute("Sheet", keys_.ordinal(*sheet));
    else throw ReferenceError("XML sheet is unavailable at " + part.path());
    point({part.number("X"), part.number("Y")});
    if (instance.definition.turns) out.attribute("Angle", static_cast<double>(instance.definition.turns) * quarter);
    for (const auto name : {"HorzFlip", "VertFlip", "ShowOrigin", "CustomMarkingFont", "MarkingFontAll", "Selected", "Locked"})
        flag(name);
    if (const auto value = part.integer("ShowNumbers"); value > 0 || value != style.default_number_visibility())
        out.attribute("ShowNumbers", xml_label(value, show));
    const auto size = part.number("MarkingFontSize");
    const auto integral = round_integral(size);
    out.attribute("MarkingFontSize", integral);
    if (profile.current_fields) out.attribute("MarkingFontSizeFloat", size);
    else if (size != integral)
        notices.add("fractional-font-size", "This DCHXML revision stores an integral font size.", part,
            "The current size remains available in the model.");
    const auto group = part.get("GroupRef");
    if (const auto* target = std::get_if<Record>(&group)) out.attribute("Group", keys_.groups.at(*target));
    else if (!std::holds_alternative<Null>(group)) throw ReferenceError("XML group is unavailable at " + part.path());
    const auto part_string = part.text("PartString");
    if (!part_string.empty()) {
        if (profile.current_fields) out.attribute("PartString", part_string);
        else notices.add("component-part-string", "This DCHXML revision omits the placed component's PartString.", part,
            "The original text remains available in the model.");
    }
    field(part, "RefDes");
    field(part, "PartRefDes", "PartDescriptor");
    for (const auto name : {"PartName", "Value", "Name"}) field(part, name);
    if (profile.current_fields) {
        const auto name = part.text("Name");
        const auto base = part.text("BaseName");
        if (base.empty() && !name.empty()) {
            field("BaseName", name);
            notices.add("schematic-xml-placed-name-default", "Current DCHXML initializes the empty base name from the placed name.",
                part, "The source base name remains editable.", Severity::info);
        } else field("BaseName", base);
        for (const auto label : {"Manufacturer", "Datasheet"}) field(part, label);
    }
    auto actual = part.text("LibPath");
    auto variable = part.text("LibPath_Variable");
    if (options.path_variables) variable = options.path_variables->select(variable, actual, project_dir);
    if (variable.find_first_not_of(u' ') == variable.npos) variable = actual;
    out.begin("LibPath");
    field("Path", actual);
    field("Var", variable);
    out.end();
    placement_fields(part);
    out.begin("Pins");
    std::size_t pin_index = 0;
    for (const auto& pin : records_.children(part, "Pins", "Pin")) {
        out.begin("Pin");
        if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(pin_index));
        ++pin_index;
        out.attribute("NetId", output_key(keys_.nets, pin.get("Net")));
        if (pin.boolean("NoConnect")) out.attribute("NotConnected", true);
        out.end();
    }
    out.end();
    category(part, "Component_", false);
    out.end();
}

void LibraryEncoder::write_instances(const SchematicXmlOutputOptions& options, std::u16string_view project_dir) {
    out.begin("Components");
    for (const auto& instance : instances_) placement(instance, options, project_dir);
    out.end();
}
} // namespace

void SchematicXmlEncoder::encode() {
    out_.begin("Source");
    out_.attribute("Type", "DipTrace-Schematic");
    out_.attribute("Version", declaration_);
    out_.attribute("Units", unit_name(units_.unit()));
    {
        const xml::OutputContext context{.units = units_.unit(), .diagnostics = options_.diagnostics, .text_layout = options_.text_layout};
        LibraryEncoder library(out_, version_, declaration_, context, keys_, records_, design_.child("Pages").child_count("Page"));
        library.encode(design_, options_, project_dir_);
        out_.begin("Schematic");
        sheet_settings();
        settings();
        project_libraries();
        out_.begin("DesignCache");
        out_.attribute("Count", design_.integer("DesignCache_Count") + 1);
        out_.end();
        net_classes();
        erc(design_.child("Settings"));
        library.write_instances(options_, project_dir_);
    }
    nets();
    pairs();
    buses();
    connectors();
    drawings();
    tables();
    simulator();
    groups();
    out_.end();
    out_.end();
    records_.report(options_.diagnostics, "dchxml");
}

} // namespace diptrace::detail
