#include "schematic_xml_encoder.hpp"
#include "schematic_angles.hpp"
#include "xml_catalog_output.hpp"
#include "xml_footprint_output.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {

#include "generated/symbol_xml_vocabulary.inc"
namespace alignment {
#include "generated/physical_xml_vocabulary.inc"
}

std::string pattern_name(std::size_t index) { return "PatType" + std::to_string(index); }
std::string component_name(std::size_t index) { return "CompType" + std::to_string(index); }
constexpr auto full_turn = 2. * std::numbers::pi;
constexpr auto quarter = full_turn / 4.;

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
        plan(cache, design, options.path_variables, project_dir);
        classifications(cache);
        share_patterns();
        share_symbols();
        envelope("DipTrace-ComponentLibrary");
        component_catalogue_.write(out);
        const auto folders = schematic_children(cache, "Subfolders", "Folder");
        if (!folders.empty()) {
            out.begin("SubFolders");
            for (const auto& folder : folders) field(folder, "Item", "Name");
            out.end();
        }
        envelope("DipTrace-PatternLibrary");
        pattern_catalogue_.write(out);
        pad_styles();
        out.begin("Patterns");
        for (const auto index : unique_patterns_)
            footprint(index, patterns_[index].keys, pattern_name(patterns_[index].style), &pattern_catalogue_);
        out.end();
        out.end();
        out.begin("Components");
        for (std::size_t index = 0; index < slots_.size(); ++index) {
            out.begin("Component");
            out.attribute("ComponentStyle", component_name(index));
            const auto& variants = slots_[index];
            for (std::size_t variant = 0; variant < variants.size(); ++variant)
                write_symbol(variants[variant], variant == 0 ? &options : nullptr, project_dir);
            out.end();
        }
        out.end();
        out.end();
    }

    void write_instances(const SchematicXmlOutputOptions&, std::u16string_view project_dir);

private:
    struct Physical { Record pattern; XmlFootprintKeys keys; std::size_t style = 0; };
    struct Variant {
        Record symbol;
        std::size_t pattern;
        bool placed = false;
        std::int64_t turns = 0;
        Record placement_datasheet{};
        bool used_by_instance = false;
    };
    struct Style { std::size_t slot, variant; };
    struct Instance { Variant definition; Style style{}; };
    enum class SymbolProjection { complete, placement_match };
    struct PinPads {
        std::unordered_set<std::int64_t> unavailable;
        std::vector<std::size_t> assigned;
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

    PinPads pin_reservations(const Record& symbol, const Record& pattern) const {
        PinPads result;
        if (symbol.integer("PartType") != 0) return result;
        for (const auto& pin : schematic_children(symbol, "Pins", "Pin")) {
            if (!pin.boolean("Enabled")) continue;
            const auto value = pin.get("Pad");
            if (const auto unavailable = xml_missing_key(value)) {
                if (*unavailable >= 0) result.unavailable.insert(*unavailable);
            } else if (const auto replacement = keys_.replacement_pad_number(pin)) {
                if (*replacement >= 0 && !replacement_pad(pattern, *replacement)) result.unavailable.insert(*replacement);
            } else if (const auto* target = std::get_if<Record>(&value)) {
                result.assigned.push_back(target->ordinal());
            } else {
                const auto number = pin.integer("Number");
                if (number >= 0) result.unavailable.insert(number);
            }
        }
        return result;
    }

    std::size_t physical(const Record& pattern, PinPads pins, std::optional<std::u16string> model_path = {}) {
        XmlFootprintKeys keys(pattern, std::move(pins.unavailable), XmlFootprintScope::schematic, pins.assigned);
        const auto index = include_schematic(pattern, keys, std::move(model_path));
        patterns_.push_back({pattern, std::move(keys)});
        return index;
    }

    std::string capture(auto&& emit) {
        // Reuse the real writer for equality. Only these two candidate
        // fragments can coexist, regardless of the size of the library.
        xml::Writer saved;
        std::swap(out, saved);
        try {
            emit();
            auto signature = std::move(out).finish();
            std::swap(out, saved);
            return signature;
        } catch (...) {
            std::swap(out, saved);
            throw;
        }
    }

    std::string pattern_signature(std::size_t index) {
        return capture([&] { footprint(index, patterns_[index].keys, std::string_view{}, &pattern_catalogue_); });
    }

    void classifications(const Record& cache) {
        if (cache.child_count("Categories")) component_catalogue_.seed(cache.child("Categories"));
        if (cache.child_count("PatternCategories")) pattern_catalogue_.seed(cache.child("PatternCategories"));
        for (const auto& pattern : patterns_) pattern_catalogue_.reserve(pattern.pattern);
        for (const auto& slot : slots_)
            for (const auto& variant : slot) component_catalogue_.reserve(variant.symbol);
        for (const auto& instance : instances_) component_catalogue_.reserve(instance.definition.symbol);
        for (const auto& pattern : patterns_) pattern_catalogue_.include(pattern.pattern);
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

    void share_symbols() {
        if (instances_.empty()) return;
        std::unordered_map<std::size_t, std::vector<Style>> candidates;
        std::unordered_map<std::size_t, std::vector<Style>> grouped;
        const auto variant_at = [&](Style style) -> Variant& { return slots_[style.slot][style.variant]; };
        const auto signature = [&](const Variant& v, SymbolProjection mode = SymbolProjection::complete,
                                   bool include_datasheet = true) {
            return capture([&] { write_symbol(v, nullptr, {}, mode, include_datasheet); });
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
        std::optional<std::unordered_map<std::size_t, std::vector<Style>>> blank_datasheets;
        const auto share_placement_datasheet = [&](const Variant& placement) -> std::optional<Style> {
            const auto link = std::get<std::u16string>(placement.symbol.get("Datasheet", u""));
            if (link.empty()) return std::nullopt;
            if (!blank_datasheets) {
                blank_datasheets.emplace();
                for (auto slot = active_slots_; slot < slots_.size(); ++slot)
                    for (std::size_t index = 0; index < slots_[slot].size(); ++index) {
                        const auto& variant = slots_[slot][index];
                        if (!variant.placed && variant.symbol.get("Datasheet", u"") == Value{u""})
                            (*blank_datasheets)[hash(signature(variant, SymbolProjection::complete, false))]
                                .push_back({slot, index});
                    }
            }
            // Older XML revisions carry the placed datasheet in its style.
            // Reuse a compatible style outside the active cache when its
            // other placements can still resolve their original values.
            const auto projected = signature(placement, SymbolProjection::complete, false);
            const auto bucket = blank_datasheets->find(hash(projected));
            if (bucket == blank_datasheets->end()) return std::nullopt;
            for (const auto style : bucket->second) {
                auto& variant = variant_at(style);
                if (variant.used_by_instance &&
                    (!variant.placement_datasheet.valid() || variant.placement_datasheet.text("Datasheet") != link)) continue;
                if (signature(variant, SymbolProjection::complete, false) != projected) continue;
                variant.placement_datasheet = placement.symbol;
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
            else if (const auto shared = share_placement_datasheet(instance.definition)) instance.style = *shared;
            else {
                instance.style = {slots_.size(), 0};
                slots_.push_back({instance.definition});
                bucket.push_back(instance.style);
            }
            variant_at(instance.style).used_by_instance = true;
        }
    }

    void plan(const Record& cache, const Record& design, const std::optional<PathVariables>& paths,
            std::u16string_view project_dir) {
        for (const auto& style : schematic_children(cache, "PadStyles", "PadStyle")) include_pad_style(style);
        for (const auto& pattern : schematic_children(cache, "Patterns", "Pattern")) {
            if (!schematic_children(pattern, "InternalConnections", "IntCon").empty())
                notices.add("pattern-internal-connections", "An unused DCHXML footprint has no symbol to hold its internal connections.",
                    pattern, "The source connections remain editable.");
            (void)physical(pattern, {});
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
        for (const auto& part : records_.children(design, "Components", "Part")) {
            const auto turn = quarter_turns(part.number("Angle"), 360.);
            const auto pattern = records_.footprint(part);
            std::optional<std::u16string> model_path;
            if (paths) {
                const auto model = pattern.child("Model3D");
                model_path = paths->select(model.text("Model3DFile_Variable"), model.text("Model3DFile"), project_dir);
            }
            instances_.push_back({{part, physical(pattern, pin_reservations(part, pattern), std::move(model_path)), true, turn}});
            if (part.number("Angle") != static_cast<double>(turn) * 90.)
                notices.add("schematic-angle-normalization", "DCHXML placement uses quarter turns.", part,
                    "The current angle remains editable.", Severity::info);
        }
    }

    void append_slot(const Record& slot) {
        if ((!profile.current_fields || !slot.child_count("Definition")) &&
                (!slot.text("LibPath").empty() || !std::get<std::u16string>(slot.get("VariablePath", u"")).empty()))
            notices.add("cache-slot-path", "DCHXML omits cached file paths.", slot, "The source paths remain editable.");
        if (slot.get("Model3DFile_Variable", u"") != Value{u""})
            notices.add("unattached-model-path", "DCHXML omits a path without an owning 3D definition.", slot,
                "Physical definitions keep their own model paths.");
        auto& variants = slots_.emplace_back();
        for (const auto& definition : slot.children("Definition")) {
            const auto symbol = definition.child("Part");
            const auto pattern = definition.child("Pattern");
            variants.push_back({symbol, physical(pattern, pin_reservations(symbol, pattern))});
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

    void local_group(const Record& row, std::span<const std::int64_t> groups) {
        const auto key = xml_selection(row, "GroupRef", groups);
        if (key >= 0) out.attribute("Group", key);
    }

    std::int64_t pad_key(const Record& row, const Physical& physical, bool hierarchy) const {
        if (hierarchy) return output_pin_number(row, keys_);
        const auto pad = row.get("Pad");
        if (const auto unavailable = xml_missing_key(pad)) return *unavailable;
        if (const auto replacement = keys_.replacement_pad_number(row)) {
            if (const auto target = replacement_pad(physical.pattern, *replacement))
                return physical.keys.objects.front().at(target->ordinal());
            return *replacement;
        }
        if (const auto* target = std::get_if<Record>(&pad)) {
            if (const auto key = physical.keys.omitted_pad(target->ordinal())) {
                notices.add("inactive-pad-assignment", "DCHXML keeps the pin assignment as a pad key with no target.",
                    row, "The source pad and assignment remain editable.");
                return *key;
            }
            return physical_pad(row, "Pad", physical.keys);
        }
        return row.integer("Number");
    }

    void pin(const Record& row, const Variant& definition, bool hierarchy, std::span<const std::int64_t> groups,
            SymbolProjection projection) {
        out.begin("Pin");
        point(definition_point({row.number("X"), row.number("Y")}, definition.turns));
        attr(row, "Locked");
        out.attribute("Type", xml_label(row.integer("Type"), pin_types));
        out.attribute("ElectricType", xml_label(row.integer("ElectricType"), electric_types));
        auto turn = row.integer("Orientation");
        if (definition.placed) turn = ((turn % 4) + 4 + definition.turns) % 4;
        out.attribute("Orientation", turn >= 0 && turn < 4 ? turn * 90 : turn);
        out.attribute("PadId", pad_key(row, patterns_[definition.pattern], hierarchy));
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
        } else if (!definition.placed) local_group(row, groups);
        optional_text(row, "SpiceSignal", "ModelSig");
        optional_text(row, "Name");
        if (const auto repaired = keys_.repaired_connector(row); hierarchy && repaired)
            field("PadNumber", repaired->text("RefDes"));
        else optional_text(row, "PadNumber", "StringNumber");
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
            SymbolProjection projection) {
        const auto type = row.integer("Type");
        out.begin("Shape");
        out.attribute("Type", xml_label(type, drawing_types));
        attr(row, "Locked");
        if (projection == SymbolProjection::complete) local_group(row, groups);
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
            std::u16string_view project_dir = {}, SymbolProjection projection = SymbolProjection::complete,
            bool include_datasheet = true) {
        const auto& symbol = variant.symbol;
        const auto& physical = patterns_[variant.pattern];
        const auto type = symbol.integer("PartType");
        if (!variant.placed) {
            const auto validation = std::get<Tuple>(symbol.get("Verification"));
            if (std::ranges::any_of(validation, [](const auto& value) { return std::get<bool>(value); }))
                notices.add("symbol-verification", "DCHXML omits saved verification states.", symbol, "Verification can be repeated in the editor.");
            if (!symbol.text("ModelNote").empty())
                notices.add("symbol-model-note", "DCHXML omits the simulation model note.", symbol, "Model text and details remain available.");
        }
        if (!symbol.boolean("Enabled"))
            notices.add("inactive-library-state", "DCHXML imports a cached symbol as active.", symbol,
                "Definition content remains available in the output.");
        out.begin("Part");
        const auto designator = variant.placed ? library_refdes_prefix(symbol.text("RefDes")) : symbol.text("RefDes");
        if (!designator.empty()) out.attribute("RefDes", designator);
        out.attribute("PartType", xml_label(type, part_types));
        if (const auto value = symbol.integer("ShowNumbers"); value > 0)
            out.attribute("ShowNumbers", xml_label(value, show));
        out.attribute("Type", xml_label(symbol.integer("Type"), symbol_types));
        out.attribute("Int1", output_hierarchy_page(symbol, keys_, pages_, "DCHXML"));
        attr(symbol, "Int2", "Number2");
        const bool swap_axes = variant.turns % 2 != 0;
        out.attribute("Width", scale.from_shared(symbol.number(swap_axes ? "Height" : "Width")));
        out.attribute("Height", scale.from_shared(symbol.number(swap_axes ? "Width" : "Height")));
        attr(symbol, "LockTypeChange", "LockProperties");
        if (!variant.placed && symbol.integer("SubfolderIndex") >= 0) attr(symbol, "SubFolderIndex", "SubfolderIndex");
        optional_text(symbol, "Name");
        field(symbol, "PartName");
        optional_text(symbol, "Value");
        out.begin("Origin");
        point(definition_point({symbol.number("Origin_X"), symbol.number("Origin_Y")}, variant.turns));
        out.end();
        if (include_datasheet) optional_text(variant.placement_datasheet.valid() ? variant.placement_datasheet : symbol, "Datasheet");
        spice(symbol);
        optional_text(symbol, "Manufacturer");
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
        const auto omitted = [&](const Record& row) {
            notices.add("inactive-library-records", "DCHXML omits an inactive symbol member.", row, "The source member remains editable.");
        };
        out.begin("Pins");
        for (const auto& row : pins)
            if (row.boolean("Enabled")) pin(row, variant, type == 4, group_keys, projection);
            else if (!variant.placed) omitted(row);
        out.end();
        out.begin("Shapes");
        for (const auto& row : shapes)
            if (row.boolean("Enabled") && (!variant.placed || !row.boolean("MarkingGenerated"))) drawing(row, variant, group_keys, projection);
            else if (!variant.placed) omitted(row);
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
        user_fields(symbol);
        out.begin("Pattern");
        out.attribute("Style", pattern_name(physical.style));
        out.end();
        const auto connections = schematic_children(physical.pattern, "InternalConnections", "IntCon");
        if (!connections.empty()) {
            out.begin("InternalConnections");
            for (const auto& pair : connections) {
                const auto key = [&](std::string_view role, std::string_view ordinal) {
                    const auto value = pair.get(role);
                    return std::holds_alternative<Record>(value) ? physical_pad(pair, role, physical.keys)
                        : xml_missing_key(value).value_or(pair.integer(ordinal));
                };
                out.begin("IntCon");
                out.attribute("X", key("Pad1", "X"));
                out.attribute("Y", key("Pad2", "Y"));
                out.end();
            }
            out.end();
        }
        out.end();
    }

    void placement_marking(const Record&, std::span<const Value>, bool show_part);
    void placement_fields(const Record&);
    void placement(const Instance&, const SchematicXmlOutputOptions&, std::u16string_view project_dir);

    const SchematicKeyPlan& keys_;
    const SchematicOutputRecords& records_;
    std::size_t pages_;
    int version_;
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
    if (const auto value = part.integer("ShowNumbers"); value > 0) out.attribute("ShowNumbers", xml_label(value, show));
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
    field(part, "RefDes");
    field(part, "PartRefDes", "PartDescriptor");
    for (const auto name : {"PartName", "Value", "Name"}) field(part, name);
    if (profile.current_fields)
        for (const auto name : {"BaseName", "Manufacturer", "Datasheet", "PartString"}) field(part, name);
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
    for (const auto& pin : records_.children(part, "Pins", "Pin")) {
        out.begin("Pin");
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
