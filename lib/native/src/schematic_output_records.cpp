#include "schematic_output_records.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_xml_library.hpp"
#include "xml_catalog_output.hpp"

#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/model.hpp>
#include <diptrace/value.hpp>

#include <algorithm>
#include <limits>
#include <numeric>
#include <tuple>

namespace diptrace::detail {

std::u16string project_schematic_pin_label(const Record& pin, std::u16string label, const Record* target,
                                          std::span<const Record> live_pads, const ExportNotices& notices) {
    auto target_label = target ? target->text("StringNumber") : std::u16string{};
    const auto selected = lowercase_text(target_label);
    const auto authored = lowercase_text(label);
    if (authored.empty() || authored == selected) return label;

    std::size_t authored_count = 0, selected_count = 0;
    for (const auto& pad : live_pads) {
        const auto candidate = lowercase_text(pad.text("StringNumber"));
        authored_count += candidate == authored;
        selected_count += candidate == selected;
    }
    if (authored_count != 1) return label;

    // DipTrace 5.3 also recovers an unassigned pin from a unique label.
    if (!target) {
        notices.add("schematic-pin-label-conflict", "Omitted a pin label that would assign a pad in DipTrace 5.3.",
                    pin, "The file keeps the pin unassigned. The source pin label remains in the editable model.");
        return {};
    }

    // An empty label leaves the saved selector authoritative.
    notices.add("schematic-pin-label-conflict", "Changed a pin label that would select a different pad in DipTrace 5.3.",
                pin, "The file retains the selected pad. The source pin label remains in the editable model.");
    if (!selected.empty() && selected_count == 1) return target_label;
    return {};
}

namespace {

constexpr auto omitted_index = std::numeric_limits<std::size_t>::max();

bool empty_drawing(const Record& row) {
    if (row.kind() != "Shape" || row.integer("Type") != 0) return false;
    for (const auto name : {"Group", "PadId", "RelatedNet", "RelatedBus"}) {
        const auto value = row.get(name, Null{});
        if (const auto* index = std::get_if<std::int64_t>(&value); index && *index >= 0) return false;
    }
    return schematic_children(row, "Points_New", "pt").empty()
        && std::ranges::none_of(schematic_children(row, "TextLine", "pt"), [](const Record& line) {
            return !line.text("Text").empty();
        });
}

std::size_t physical_count(const Record& pattern, std::string_view collection, std::string_view kind) {
    return pattern.child_count(collection) ? pattern.child(collection).child_count(kind) : 0;
}

void check_footprint_replacement(const Record& old, const Record& part, const Record& row) {
    for (const auto& use : row.incoming()) {
        bool internal = false;
        for (auto owner = std::optional{use.source}; owner; owner = owner->parent())
            if (*owner == old) { internal = true; break; }
        if (internal) continue;
        if (row.type() == "Pad" && use.name == "Pad" && use.source.type() == "Pin"
                && use.source.parent()->parent() == part) continue;
        throw ReferenceError("multipart footprint selection would remove the target of " + use.source.path() + '/' + use.name);
    }
    for (const auto& child : row.children()) check_footprint_replacement(old, part, child);
}

bool classifies_xml_footprint(const Record& symbol, const Record& pattern) {
    if (pattern.integer("Pattern_CategoryIndex") != 0 || !pattern.text("Pattern_CategoryName").empty()) return true;
    const auto type = symbol.integer("PartType");
    const auto context = type == 2 ? UnattachedPatternContext::net_port : UnattachedPatternContext::ordinary;
    if (!is_unattached_schematic_pattern(pattern, context)) return true;
    // A real or unresolved pin selector can still require an XML footprint.
    return type == 0 && std::ranges::any_of(schematic_children(symbol, "Pins", "Pin"), [](const auto& pin) {
        return pin.boolean("Enabled") && !std::holds_alternative<Null>(pin.get("Pad", Null{}));
    });
}

} // namespace

bool empty_schematic_symbol_drawing(const Record& row) {
    return row.type() == "SymbolDrawing" && !row.boolean("Enabled") && empty_drawing(row)
        && !row.boolean("Locked") && !row.boolean("MarkingGenerated")
        && !optional_boolean(row, "ShowPart", false) && row.incoming().empty()
        && std::holds_alternative<Null>(row.get("GroupRef", Null{}))
        && std::holds_alternative<Null>(row.get("UserField", Null{}));
}

bool SchematicOutputRecords::reconstructs_omitted_catalogue(const Record& schematic, const Record& catalogue,
        std::optional<asc::Encoding> asc_encoding) const {
    const auto slots = children(schematic.child("CacheLib"), "Slots", "Slot");
    const auto links = children(schematic, "DesignCache_Links", "Link");
    const auto last = schematic.integer("DesignCache_Count");
    if (last < -1 || (last >= 0 && static_cast<std::uint64_t>(last) >= links.size())) return false;

    std::vector<Record> classified;
    std::unordered_set<Record, RecordHash> included;
    const auto include = [&](const Record& slot) {
        if (!included.insert(slot).second) return;
        for (const auto& definition : slot.children("Definition")) {
            const auto pattern = definition.child("Pattern");
            if (classifies_xml_footprint(definition.child("Part"), pattern)) classified.push_back(pattern);
            if (asc_encoding) break; // ASC saves only the first footprint in a cache slot.
        }
    };
    // A later XML export sees the active selections first, with the remaining
    // cache entries and placements following in their saved order.
    for (std::int64_t index = 0; index <= last; ++index) {
        const auto slot = links[static_cast<std::size_t>(index)].target("Slot");
        if (!slot) return false;
        include(*slot);
    }
    for (const auto& slot : slots) include(slot);
    for (const auto& part : children(schematic, "Components", "Part")) {
        const auto pattern = footprint(part);
        if (classifies_xml_footprint(part, pattern)) classified.push_back(pattern);
    }
    return reconstructs_pattern_catalogue(catalogue, classified, asc_encoding);
}

void SchematicOutputRecords::report_omitted_resources(const Record& schematic, const ExportNotices& notices,
        std::optional<asc::Encoding> asc_encoding) const {
    const auto cache = schematic.child("CacheLib");
    if (cache.child_count("ComponentStyles")) {
        const auto styles = cache.child("ComponentStyles");
        if (styles.child_count("Slot"))
            notices.add("supplemental-component-styles", "The destination omits independent component style definitions.",
                        styles, "Placed parts and the design cache are saved separately.");
    }
    for (const auto& [collection, entry] : {std::pair{"Patterns", "Pattern"}, {"PadStyles", "PadStyle"}}) {
        if (!cache.child_count(collection)) continue;
        const auto resources = cache.child(collection);
        if (resources.child_count(entry))
            notices.add("standalone-library-resources", "The destination omits standalone XML library resources.",
                        resources, "Embedded definitions remain in the output.");
    }
    if (cache.child_count("PatternCategories")) {
        const auto catalogue = cache.child("PatternCategories");
        if (!catalogue.child_count("Category")) return;
        if (reconstructs_omitted_catalogue(schematic, catalogue, asc_encoding))
            notices.add("reconstructed-pattern-catalogue", "The pattern catalogue can be rebuilt from footprint classifications.",
                        catalogue, "The category names, keys and order are retained.", Severity::info);
        else
            notices.add("unused-pattern-catalog", "The destination has no standalone pattern catalogue.",
                        catalogue, "Cached definitions retain their classifications.");
    }
}

SchematicOutputRecords::SchematicOutputRecords(const Record& schematic, SchematicOutputProfile profile, const ExportNotices* notices) {
    if (profile != SchematicOutputProfile::all)
        for (const auto& [collection, kind, omitted_in_xml] : {
                std::tuple{"Components", "Part", true}, {"PageConnectors", "PageConnector", false},
                {"Shapes", "Shape", true}, {"Nets", "Net", false}, {"Buses", "Bus", false},
                {"Groups", "Group", false}, {"Tables", "Table", true}}) {
            if (profile == SchematicOutputProfile::compact || omitted_in_xml) collect(schematic, collection, kind);
        }
    const auto parts = children(schematic, "Components", "Part");
    select_footprints(parts, notices);
    if (profile != SchematicOutputProfile::all) {
        std::unordered_set<Record, RecordHash> collected_patterns;
        for (const auto& part : parts) {
            collect(part, "Pins", "Pin");
            if (profile == SchematicOutputProfile::xml) collect(part, "Shapes", "Shape");
            if (!part.child_count("Pattern")) continue;
            const auto pattern = footprint(part);
            if (!footprints_.empty() && !collected_patterns.insert(pattern).second) continue;
            collect(pattern, "Pads", "Pad", true);
            collect(pattern, "Shapes", "Shape", true);
            collect(pattern, "Holes", "Hole", true);
            collect(pattern, "Dimensions", "Dimension");
        }
        for (const auto& row : omitted_order_) check_incoming(row, profile == SchematicOutputProfile::xml);
    }
    project_footprint_assignments(notices);
}

void SchematicOutputRecords::select_footprints(std::span<const Record> parts, const ExportNotices* notices) {
    struct Group { Record first; std::vector<Record> others; };
    struct Candidate { Record part, pattern; std::u16string name; std::size_t pads; };
    std::unordered_map<std::u16string, Group> groups;
    for (const auto& part : parts) {
        if (!part.boolean("Enabled") || !part.boolean("AllowParts") || !part.child_count("Pattern")) continue;
        const auto reference = part.text("RefDes");
        if (reference.empty()) continue;
        auto [entry, inserted] = groups.try_emplace(reference, Group{part, {}});
        if (!inserted) entry->second.others.push_back(part);
    }
    const auto candidate = [](const Record& part) {
        auto pattern = part.child("Pattern");
        return Candidate{part, pattern, pattern.text("Name"), physical_count(pattern, "Pads", "Pad")};
    };
    for (const auto& [reference, group] : groups) {
        (void)reference;
        if (group.others.empty()) continue;
        std::vector<Candidate> candidates;
        candidates.reserve(1 + group.others.size());
        candidates.push_back(candidate(group.first));
        for (const auto& part : group.others) candidates.push_back(candidate(part));
        const auto end = candidates.end();
        auto preferred = std::find_if(candidates.begin(), end, [](const Candidate& value) {
            return value.name.find_first_not_of(u' ') != std::u16string::npos;
        });
        if (preferred == end || preferred->pads <= 2) {
            const auto populated = std::find_if(candidates.begin() + 1, end, [](const Candidate& value) { return value.pads > 2; });
            if (populated != end) preferred = populated;
        }
        if (preferred == end) continue;
        for (const auto& entry : candidates)
            if (entry.name != preferred->name) footprints_.emplace(entry.part, preferred->pattern);
    }
    if (footprints_.empty()) return;
    for (const auto& part : parts) {
        if (!footprints_.contains(part)) continue;
        const auto original = part.child("Pattern");
        check_footprint_replacement(original, part, original);
        if (notices) {
            const bool authored = original.text("Name").find_first_not_of(u' ') != std::u16string::npos
                || physical_count(original, "Pads", "Pad") > 2 || physical_count(original, "Shapes", "Shape") > 2
                || physical_count(original, "Holes", "Hole") > 2 || physical_count(original, "Dimensions", "Dimension") != 0;
            notices->add("multipart-footprint-selection", "This symbol uses its multipart component's preferred footprint in the output.",
                part, "The current footprint stays editable.", authored ? Severity::warning : Severity::info);
        }
    }
}

void SchematicOutputRecords::project_footprint_assignments(const ExportNotices* notices) {
    for (const auto& [part, preferred] : footprints_) {
        if (part.integer("PartType") != 0) continue;
        const auto old_pads = physical_count(part.child("Pattern"), "Pads", "Pad");
        const auto pads = schematic_children(preferred, "Pads", "Pad");
        for (const auto& pin : children(part, "Pins", "Pin")) {
            if (!pin.boolean("Enabled")) continue;
            const auto encoded = pin.integer("Number");
            if (encoded < 0) continue;
            const auto selection = pin.get("Pad");
            const auto* previous = std::get_if<Record>(&selection);
            const auto index = static_cast<std::uint64_t>(encoded);
            const bool exists = pads.size() > 2 && index > 0 && index < pads.size() - 1;
            if (!previous && old_pads > 2) {
                if (exists && std::holds_alternative<UnresolvedReference>(selection))
                    throw ReferenceError("multipart footprint selection would change the pin's pad assignment at " + pin.path());
                continue;
            }
            auto number = encoded;
            if (exists) {
                const auto& target = pads[static_cast<std::size_t>(index)];
                if (previous && (previous->text("StringNumber") != target.text("StringNumber")
                            || previous->follows_ordinal("Number_New") != target.follows_ordinal("Number_New")))
                    throw ReferenceError("multipart footprint selection would change the pin's pad assignment at " + pin.path());
                number = static_cast<std::int64_t>(ordinal(target));
            } else if (previous && notices) {
                notices->add("multipart-pad-assignment", "The selected footprint has no pad at this pin's saved position.",
                    pin, "The output retains the unavailable position.");
            }
            replacement_pad_numbers_.emplace(pin, number);
        }
    }
}

void SchematicOutputRecords::project_inherited_cache_pad_numbers(const Record& schematic, const ExportNotices& notices) {
    if (!schematic.child_count("CacheLib")) return;
    for (const auto& slot : children(schematic.child("CacheLib"), "Slots", "Slot")) {
        const auto definitions = slot.children("Definition");
        if (definitions.size() < 2) continue;
        const auto pads = schematic_children(definitions.front().child("Pattern"), "Pads", "Pad");
        if (pads.size() <= 2) continue;
        const auto explicit_keys = std::ranges::count_if(pads, [](const Record& pad) { return pad.has("Id"); });
        if (!explicit_keys) continue;
        const auto keys = schematic_source_pad_keys(pads);
        for (const auto& definition : std::span{definitions}.subspan(1)) {
            const auto part = definition.child("Part");
            if (part.integer("PartType") != 0
                    || !is_unattached_schematic_pattern(definition.child("Pattern"), UnattachedPatternContext::secondary))
                continue;
            const auto pins = schematic_children(part, "Pins", "Pin");
            if (std::ranges::any_of(pins, [](const Record& pin) {
                    return pin.boolean("Enabled") && !std::holds_alternative<Null>(pin.get("Pad"));
                })) continue;
            for (const auto& pin : pins) {
                if (!pin.boolean("Enabled")) continue;
                const auto key = pin.integer("Number");
                if (key < 0) continue;
                const auto found = keys.find(key);
                if (found != keys.end() && selects_interior_schematic_pad(found->second, pads.size())) {
                    if (keys.size() < static_cast<std::size_t>(explicit_keys)
                            && std::ranges::count_if(pads, [key](const Record& pad) {
                                return pad.has("Id") && pad.integer("Id") == key;
                            }) > 1)
                        throw ReferenceError("inherited cached pin pad key is ambiguous at " + pin.path());
                    replacement_pad_numbers_.emplace(pin, static_cast<std::int64_t>(ordinal(pads[found->second])));
                } else {
                    const auto unavailable = output_unavailable_pad_number(pin, key, pads.size(), notices);
                    if (unavailable != key) replacement_pad_numbers_.emplace(pin, unavailable);
                }
            }
        }
    }
}

Record SchematicOutputRecords::footprint(const Record& part) const {
    const auto found = footprints_.find(part);
    return found != footprints_.end() ? found->second : part.child("Pattern");
}

std::optional<std::int64_t> SchematicOutputRecords::replacement_pad_number(const Record& pin) const {
    const auto found = replacement_pad_numbers_.find(pin);
    return found != replacement_pad_numbers_.end() ? std::optional{found->second} : std::nullopt;
}

void SchematicOutputRecords::collect(const Record& owner, std::string_view collection, std::string_view kind,
                                     bool boundaries) {
    if (!owner.child_count(collection)) return;
    const auto parent = owner.child(collection);
    const auto rows = parent.children(kind);
    const auto inactive = [&](const Record& row) {
        if (kind == "Pad") return !row.follows_ordinal("Number_New");
        if (boundaries && kind == "Shape") return row.integer("Type") <= 0;
        return !row.boolean("Enabled");
    };
    std::vector<std::size_t> projected;
    std::size_t kept = 0;
    for (std::size_t index = 0; index != rows.size(); ++index) {
        const auto& row = rows[index];
        const auto boundary = boundaries && (index == 0 || index + 1 == rows.size());
        if (!boundary && inactive(row)) {
            if (projected.empty()) {
                projected.resize(rows.size());
                std::iota(projected.begin(), projected.end(), std::size_t{0});
            }
            projected[index] = omitted_index;
            omit(row);
        } else {
            if (!projected.empty()) projected[index] = kept;
            ++kept;
        }
    }
    if (!projected.empty()) ordinals_.emplace(parent, std::move(projected));
}

std::vector<Record> SchematicOutputRecords::children(const Record& owner, std::string_view collection,
                                                      std::string_view kind) const {
    if (!owner.child_count(collection)) return {};
    const auto parent = owner.child(collection);
    auto rows = parent.children(kind);
    if (const auto projected = ordinals_.find(parent); projected != ordinals_.end()) {
        std::size_t index = 0;
        std::erase_if(rows, [&](const Record&) { return projected->second[index++] == omitted_index; });
    }
    return rows;
}

std::size_t SchematicOutputRecords::ordinal(const Record& row) const {
    const auto raw = row.ordinal();
    if (ordinals_.empty()) return raw;
    const auto parent = row.parent();
    const auto projected = parent ? ordinals_.find(*parent) : ordinals_.end();
    if (projected == ordinals_.end()) return raw;
    const auto result = projected->second.at(raw);
    if (result == omitted_index) throw ReferenceError("ASC compaction removed a reference target at " + row.path());
    return result;
}

bool SchematicOutputRecords::omits(const Record& row) const {
    if (omitted_.empty()) return false;
    for (auto current = std::optional{row}; current; current = current->parent())
        if (omitted_.contains(*current)) return true;
    return false;
}

bool SchematicOutputRecords::changed(const Record& owner, std::string_view collection) const {
    return !ordinals_.empty() && owner.child_count(collection) && ordinals_.contains(owner.child(collection));
}

void SchematicOutputRecords::omit(const Record& row) {
    omitted_.insert(row);
    omitted_order_.push_back(row);
}

void SchematicOutputRecords::check_incoming(const Record& row, bool allow_unavailable_pin_pad) const {
    for (const auto& use : row.incoming())
        if (!omits(use.source) && !(allow_unavailable_pin_pad && row.type() == "Pad"
                && use.source.type() == "Pin" && use.name == "Pad"))
            throw ReferenceError("ASC compaction would remove the target of " + use.source.path() + '/' + use.name);
    for (const auto& child : row.children()) check_incoming(child, allow_unavailable_pin_pad);
}

void SchematicOutputRecords::omit_projected_drawing(const Record& shape) {
    omit(shape);
    check_incoming(shape);
}

void SchematicOutputRecords::report(const Diagnostics& diagnostics, std::string_view format) const {
    if (!diagnostics.report || omitted_order_.empty()) return;
    std::vector<std::string> empty, content;
    for (const auto& row : omitted_order_) {
        const auto blank = row.type() == "SymbolDrawing" ? empty_schematic_symbol_drawing(row) : empty_drawing(row);
        (blank ? empty : content).push_back(row.path());
    }
    auto& notices = diagnostics.report->notices;
    if (!empty.empty()) notices.push_back({"inactive-empty-drawings", std::string(format), "Empty inactive drawing slots are omitted.",
        std::move(empty), "No drawing, text or association is lost.", Severity::info, Operation::export_,
        diagnostics.file, diagnostics.label});
    if (!content.empty()) notices.push_back({"inactive-records", std::string(format), "Inactive records are omitted from this export.",
        std::move(content), "Inactive states and content remain in the model.", Severity::warning, Operation::export_,
        diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
