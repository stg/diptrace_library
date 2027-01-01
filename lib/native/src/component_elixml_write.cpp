#include "component_symbol_output.hpp"
#include "xml_footprint_output.hpp"
#include "xml_output.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <unordered_map>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_revisions.inc"
#include "generated/symbol_xml_vocabulary.inc"

LibraryApplication application(const std::optional<std::string>& version) {
    const auto selected = version ? std::string_view{*version} : component_xml_write_versions[std::size(component_xml_write_versions) - 1];
    for (std::size_t index = 0; index < std::size(component_xml_write_versions); ++index) {
        if (component_xml_write_versions[index] != selected) continue;
        const auto [current, pad_links, width] = component_xml_features[index];
        return {component_xml_write_versions[index], current, pad_links, width};
    }
    throw UnsupportedFileError("component XML application profile is not supported", "component", "elixml",
        FormatVersion{std::string(selected)}, "version");
}

struct EntryUse {
    Record entry;
    std::optional<Record> pattern{};
    std::optional<std::size_t> physical{};
    std::optional<XmlFootprintKeys> keys{};
    std::size_t style = 0;
};

void reserve(std::unordered_set<std::int64_t>& keys, const Record& row, std::string_view role) {
    if (const auto key = xml_missing_key(row.get(role)); key && *key >= 0) keys.insert(*key);
}

std::unordered_set<std::int64_t> reserved_pad_keys(const EntryUse& use) {
    std::unordered_set<std::int64_t> keys;
    for (const auto& part : use.entry.child("Parts").children("Part"))
        if (part.child_count("Pins"))
            for (const auto& pin : part.child("Pins").children("Pin")) reserve(keys, pin, "Pad");
    if (use.pattern->child_count("InternalConnections"))
        for (const auto& pair : use.pattern->child("InternalConnections").children("IntCon")) {
            reserve(keys, pair, "Pad1");
            reserve(keys, pair, "Pad2");
        }
    return keys;
}

class Encoder final : private XmlFootprintOutput {
    std::string footprint_signature(const EntryUse& use) {
        return capture([&] { footprint(*use.physical, *use.keys, std::string_view{}); });
    }

    std::vector<bool> reusable_footprints(const std::vector<EntryUse>& entries) const {
        // The name is always emitted. Only names that can repeat in the chosen
        // reuse scope need an exact comparison of their complete projections.
        std::vector<bool> reusable(entries.size());
        std::unordered_map<std::u16string, std::size_t> names;
        std::optional<std::size_t> previous;
        std::u16string previous_name;
        // A footprint on the first component occupies its own slot.
        for (std::size_t index = 1; index < entries.size(); ++index) {
            if (!entries[index].pattern) continue;
            auto name = entries[index].pattern->text("Name");
            if (profile.current_fields) {
                const auto [earlier, added] = names.try_emplace(std::move(name), index);
                if (!added) reusable[earlier->second] = reusable[index] = true;
            } else {
                if (previous && name == previous_name) reusable[*previous] = reusable[index] = true;
                previous = index;
                previous_name = std::move(name);
            }
        }
        return reusable;
    }

    std::vector<std::size_t> plan_footprints(std::vector<EntryUse>& entries) {
        const auto scope = profile.current_fields ? XmlFootprintScope::library : XmlFootprintScope::library_positional_pads;
        const auto reusable = reusable_footprints(entries);
        std::vector<std::size_t> definitions;
        std::unordered_multimap<std::size_t, std::size_t> candidates;
        std::optional<std::size_t> previous;
        std::string previous_signature;
        for (std::size_t index = 0; index < entries.size(); ++index) {
            auto& use = entries[index];
            if (!use.physical) continue;
            use.keys.emplace(*use.pattern, reserved_pad_keys(use), scope);
            if (!reusable[index]) {
                use.style = definitions.size();
                definitions.push_back(index);
                previous.reset();
                continue;
            }
            auto signature = footprint_signature(use);
            const auto hash = std::hash<std::string_view>{}(signature);
            std::optional<std::size_t> match;
            if (previous && signature == previous_signature) match = previous;
            else if (profile.current_fields) {
                const auto [begin, end] = candidates.equal_range(hash);
                for (auto item = begin; item != end; ++item)
                    if (footprint_signature(entries[item->second]) == signature) {
                        match = item->second;
                        break;
                    }
            }
            if (match) use.style = entries[*match].style;
            else {
                use.style = definitions.size();
                definitions.push_back(index);
                if (profile.current_fields) candidates.emplace(hash, index);
            }
            // Earlier profiles only keep the previous attached footprint
            // available for reuse. An unattached symbol leaves it available.
            previous = match.value_or(index);
            previous_signature = std::move(signature);
        }
        return definitions;
    }

    static bool verification(const Record& part) {
        const auto rules = std::get<Tuple>(part.get("Verification"));
        return std::any_of(rules.begin(), rules.end(), [](const Value& value) { return std::get<bool>(value); });
    }

    std::int64_t selection(const Record& owner, std::string_view role, std::span<const std::int64_t> keys,
                           const XmlFootprintKeys* footprint = nullptr) {
        const auto key = xml_selection(owner, role, keys);
        if (key >= 0 && std::holds_alternative<UnresolvedReference>(owner.get(role))) {
            if (footprint && footprint->unavailable_pad_key(key) != key)
                return unavailable_pad_selection(owner, *footprint, key);
            notices.add("unresolved-local-reference", "XML carries an unavailable selection.", owner,
                "keys for current records avoid the unavailable selection");
        }
        return key;
    }

    std::int64_t pad_selection(const Record& owner, std::string_view role, const EntryUse& use) {
        if (use.keys) return selection(owner, role, use.keys->objects[0], &*use.keys);
        return xml_selection(owner, role, {});
    }

    std::int64_t group_selection(const Record& member, std::span<const std::int64_t> keys, std::size_t active) {
        if (!profile.current_fields) {
            const auto missing = xml_missing_key(member.get("Group"));
            if (missing && *missing >= 0 && static_cast<std::uint64_t>(*missing) < active) {
                notices.add("unresolved-local-reference", "An unavailable symbol group exports as unassigned.",
                    member, "The original selector remains available in the model.");
                return -1;
            }
        }
        return selection(member, "Group", keys);
    }

    void inactive(const Record& row) {
        if (!row.boolean("Enabled"))
            notices.add("inactive-symbol-record", "XML imports this symbol record as active.", row,
                "the destination carries its editable data");
    }

    std::u16string pin_name(const Record& row) {
        auto name = row.text("Name");
        const auto terminator = name.find(u'\0');
        constexpr auto recovery = "The complete name remains in the model and in ELI output.";
        if (profile.current_fields) {
            const auto trailing_terminator = terminator != name.npos && terminator + 1 == name.size();
            const auto removed = std::erase_if(name, [](char16_t ch) {
                return (ch < 32 && ch != u'\t' && ch != u'\n' && ch != u'\r') || ch == 0xfffe || ch == 0xffff;
            });
            if (removed)
                notices.add("pin-name-xml-characters", "ELIXML omits characters in a pin name that XML cannot represent.",
                    row, recovery, trailing_terminator && removed == 1 ? Severity::info : Severity::warning);
        } else if (terminator != name.npos) {
            notices.add("pin-name-terminator", "ELIXML ends the pin name at its first NUL character.", row,
                recovery, terminator + 1 == name.size() ? Severity::info : Severity::warning);
            name.resize(terminator);
        }
        return name;
    }

    void suppliers(const Record& entry) {
        if (!entry.child_count("Suppliers")) return;
        const auto row = entry.child("Suppliers");
        report_supplier_omissions(notices, row);
        constexpr std::string_view fields[]{"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"};
        if (std::none_of(std::begin(fields), std::end(fields), [&](const auto name) { return !row.text(name).empty(); })) return;
        out.begin("Suppliers");
        for (const auto name : fields) optional_text(row, name);
        out.end();
    }

    void ordered_groups(std::span<const Record> rows, std::span<const std::int64_t> keys, geometry::Point center) {
        if (rows.empty()) return;
        const SymbolLayoutProjection projection{{}, profile.current_fields, profile.current_fields};
        out.begin("Groups");
        for (std::size_t index = 0; index < rows.size(); ++index) {
            const auto& group = rows[index];
            if (!group.boolean("Enabled")) continue;
            out.begin("Group");
            if (profile.current_fields) out.attribute("Enabled", true);
            out.attribute("Id", keys[index]);
            const auto bounds = symbol_group_bounds(group, layout, projection);
            const auto p = bounds ? bounds->center() : center;
            point({p.x - center.x, p.y - center.y});
            out.end();
        }
        out.end();
    }

    void connections(const EntryUse& use) {
        if (!use.pattern || !use.pattern->child_count("InternalConnections")) return;
        const auto pairs = use.pattern->child("InternalConnections").children("IntCon");
        if (pairs.empty()) return;
        out.begin("InternalConnections");
        for (const auto& pair : pairs) {
            const auto first = pad_selection(pair, "Pad1", use);
            const auto second = pad_selection(pair, "Pad2", use);
            if (first <= 0 || second <= 0)
                notices.add("unassigned-internal-connection", "The receiver will remove an internal connection with an unassigned endpoint.",
                    pair, "the source connection remains editable");
            out.begin("IntCon");
            out.attribute("X", first);
            out.attribute("Y", second);
            out.end();
        }
        out.end();
    }

    void part(const Record& symbol, const EntryUse& use, bool primary, std::int64_t folder) {
        const auto& entry = use.entry;
        if (primary && entry.ordinal() == 0)
            report_first_symbol_groups(notices, symbol, /*include_inactive_members=*/false);
        const auto body = symbol_body_bounds(symbol);
        const auto center = body ? body->center() : geometry::Point{0, 0};
        if (verification(symbol))
            notices.add("symbol-verification", "XML omits saved symbol verification states.", symbol, "verification can be repeated in the editor");
        inactive(symbol);
        if (primary) report_omitted_component_symbol_header(notices, symbol);
        report_primary_symbol_description(notices, symbol, primary);
        out.begin("Part");
        if (primary && !entry.text("RefDes").empty()) attr(entry, "RefDes");
        if (!primary && symbol.has("SymbolRefDes")) attr(symbol, "RefDes", "SymbolRefDes");
        out.attribute("PartType", xml_label(symbol.integer("PartType"), part_types));
        if (const auto value = symbol.integer("ShowNumbers"); value > 0)
            out.attribute("ShowNumbers", xml_label(value, show));
        out.attribute("Type", xml_label(symbol.integer("Type"), symbol_types));
        attr(symbol, "Int1", "Number1");
        attr(symbol, "Int2", "Number2");
        out.attribute("Width", scale.from_shared(body ? body->width() : 0.));
        out.attribute("Height", scale.from_shared(body ? body->height() : 0.));
        attr(symbol, "LockTypeChange", "LockProperties");
        if (!profile.current_fields || folder >= 0) out.attribute("SubFolderIndex", folder);
        if (primary) optional_text(entry, "Name");
        else if (symbol.has("SymbolName")) field(symbol, "Name", "SymbolName");
        field(symbol, "PartName");
        optional_text(symbol, "Value");
        out.begin("Origin");
        point({symbol.number("Origin_X") - center.x, symbol.number("Origin_Y") - center.y});
        out.end();
        if (primary) optional_text(entry, "Datasheet");
        else if (symbol.has("SymbolDatasheet")) field(symbol, "Datasheet", "SymbolDatasheet");
        symbol_simulation(symbol);
        if (primary) {
            optional_text(entry, "Manufacturer");
            category(entry, "Component_", true);
            suppliers(entry);
        } else if (symbol.has("SymbolManufacturer")) field(symbol, "Manufacturer", "SymbolManufacturer");

        const auto pins = component_symbol_members(symbol, "Pins", "Pin", false, notices);
        const auto shapes = component_symbol_members(symbol, "Shapes", "Shape", false, notices);
        const auto groups = symbols(symbol, "Groups", "pt");
        std::unordered_set<std::int64_t> reserved;
        // The older Component Editors load only group keys below the group count.
        if (profile.current_fields) {
            for (const auto& row : pins) reserve(reserved, row, "Group");
            for (const auto& row : shapes) reserve(reserved, row, "Group");
        }
        const auto active = static_cast<std::size_t>(std::ranges::count_if(groups,
            [](const auto& group) { return group.boolean("Enabled"); }));
        const auto allocated = xml_keys(active, 0, reserved);
        std::vector<std::int64_t> group_keys(groups.size(), -1);
        std::size_t next = 0;
        for (const auto& group : groups)
            if (group.boolean("Enabled")) group_keys[group.ordinal()] = allocated[next++];
        const bool numbered_members = profile.version != "4.3.0.5";
        out.begin("Pins");
        std::size_t pin = 0;
        for (const auto& row : pins) {
            const auto pad = std::max<std::int64_t>(0, pad_selection(row, "Pad", use));
            if (!use.pattern && pad > 0) report_unattached_component_pads(notices, entry);
            const auto name = pin_name(row);
            symbol_pin(row, center, pad, group_selection(row, group_keys, active), name,
                       numbered_members ? std::optional{pin} : std::nullopt);
            ++pin;
        }
        out.end();
        out.begin("Shapes");
        std::size_t drawing = 0;
        for (const auto& shape : shapes) {
            if (shape.integer("Type") != 10 && ((shape.has("FontName") && !shape.text("FontName").empty())
                    || optional_integer(shape, "FontColor", 0) != 0))
                notices.add("component-elixml-geometric-font", "ELIXML omits the saved font settings of a geometric symbol drawing.",
                            shape, "The font name and colour remain available in the source model for ASC and ELI.");
            symbol_drawing(shape, center, group_selection(shape, group_keys, active),
                           numbered_members ? std::optional{drawing} : std::nullopt);
            ++drawing;
        }
        out.end();
        ordered_groups(groups, group_keys, center);
        user_fields(component_symbol_user_fields_owner(notices, symbol, entry, primary));
        if (primary) {
            if (use.physical) {
                out.begin("Pattern");
                out.attribute("Style", xml_pattern_style_key(use.style));
                out.end();
            }
            connections(use);
        }
        out.end();
    }

    static std::vector<Record> symbols(const Record& owner, std::string_view collection, std::string_view item) {
        return owner.child_count(collection) ? owner.child(collection).children(item) : std::vector<Record>{};
    }

    std::size_t subfolders(const Record& library) {
        const auto folders = symbols(library, "Subfolders", "Folder");
        if (folders.empty()) return 0;
        if (profile.current_fields)
            notices.add("receiver-library-folders", "This editor version ignores component-library folder organization in XML.", library,
                "the XML and library retain folder names and selections");
        out.begin("SubFolders");
        for (const auto& folder : folders) field(folder, "Item", "Name");
        out.end();
        return folders.size();
    }

    void report_catalogue_keys(const Record& categories) {
        if (!profile.current_fields) return;
        const auto report = [&](const Record& row) {
            if (row.integer("Index") != static_cast<std::int64_t>(row.ordinal()))
                notices.add("receiver-category-keys", "This editor version regenerates ordinal catalogue keys on XML import.", row,
                    "classification names and selections remain", Severity::info);
        };
        for (const auto& category : categories.children("Category")) {
            report(category);
            for (const auto& type : category.children("Type")) {
                report(type);
                for (const auto& subtype : type.children("Subtype")) report(subtype);
            }
        }
    }

public:
    Encoder(xml::Writer& output, const XmlOutputContext& options)
        : XmlFootprintOutput(application(options.version), options, "elixml", output) {}

    void encode(const Document& document) {
        if (document.schema() != component::schema()) throw std::invalid_argument("XML output requires the component authoring schema");
        document.validate();
        const auto library = document.root().child("Library");
        std::vector<EntryUse> entries;
        for (const auto& entry : symbols(library, "Components", "Component")) {
            auto& use = entries.emplace_back(EntryUse{entry});
            if (entry.child_count("Pattern")) {
                use.pattern = entry.child("Pattern");
                use.physical = include(*use.pattern);
            }
        }
        header("DipTrace-ComponentLibrary", library);
        out.begin("Library");
        out.attribute("Type", "DipTrace-PatternLibrary");
        out.attribute("Version", profile.version);
        out.attribute("Units", unit_name(scale.unit()));
        pad_styles();
        out.begin("Patterns");
        for (const auto index : plan_footprints(entries)) {
            const auto& use = entries[index];
            footprint(*use.physical, *use.keys, xml_pattern_style_key(use.style));
        }
        out.end();
        out.end();
        const auto folder_count = subfolders(library);
        if (library.child_count("Categories")) {
            const auto categories = library.child("Categories");
            report_catalogue_keys(categories);
            catalog(categories, "Index");
        }
        out.begin("Components");
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto& use = entries[index];
            out.begin("Component");
            if (profile.version != "4.3.0.5") out.attribute("Id", index);
            bool primary = true;
            for (const auto& symbol : use.entry.child("Parts").children("Part")) {
                part(symbol, use, primary, component_symbol_folder(notices, use.entry, symbol, primary, folder_count));
                primary = false;
            }
            out.end();
        }
        out.end();
        out.end();
    }
};

std::string write_document(std::ostream* stream, const Document& document, const XmlOutputContext& context) {
    return detail::write_xml(stream, context.diagnostics, "elixml", "output was not produced", [&](xml::Writer& output) {
        Encoder(output, context).encode(document);
    });
}
} // namespace

std::span<const std::string_view> xml_write_versions() { return component_xml_write_versions; }
std::string write_elixml(const Document& document, const XmlOutputContext& context) {
    return write_document(nullptr, document, context);
}
void write_elixml_to(std::ostream& stream, const Document& document, const XmlOutputContext& context) {
    (void)write_document(&stream, document, context);
}
} // namespace diptrace::component
