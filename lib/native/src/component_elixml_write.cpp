#include "xml_footprint_output.hpp"
#include "xml_output.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>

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
    std::vector<std::int64_t> pads{};
};

std::string physical_name(std::size_t index) { return "Physical" + std::to_string(index); }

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
    static bool verification(const Record& part) {
        const auto rules = std::get<Tuple>(part.get("Verification"));
        return std::any_of(rules.begin(), rules.end(), [](const Value& value) { return std::get<bool>(value); });
    }

    std::int64_t selection(const Record& owner, std::string_view role, std::span<const std::int64_t> keys) {
        const auto key = xml_selection(owner, role, keys);
        if (key >= 0 && std::holds_alternative<UnresolvedReference>(owner.get(role)))
            notices.add("unresolved-local-reference", "XML carries an unavailable selection.", owner,
                "keys for current records avoid the unavailable selection");
        return key;
    }

    void inactive(const Record& row) {
        if (!row.boolean("Enabled"))
            notices.add("inactive-symbol-record", "XML imports this symbol record as active.", row,
                "the destination carries its editable data");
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
            const auto first = selection(pair, "Pad1", use.pads);
            const auto second = selection(pair, "Pad2", use.pads);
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
        const auto body = symbol_body_bounds(symbol);
        const auto center = body ? body->center() : geometry::Point{0, 0};
        if (verification(symbol))
            notices.add("symbol-verification", "XML omits saved symbol verification states.", symbol, "verification can be repeated in the editor");
        inactive(symbol);
        out.begin("Part");
        if (!entry.text("RefDes").empty()) attr(entry, "RefDes");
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
        optional_text(entry, "Name");
        field(symbol, "PartName");
        optional_text(symbol, "Value");
        out.begin("Origin");
        point({symbol.number("Origin_X") - center.x, symbol.number("Origin_Y") - center.y});
        out.end();
        optional_text(entry, "Datasheet");
        symbol_simulation(symbol);
        optional_text(entry, "Manufacturer");
        category(entry, "Component_", true);
        if (primary) suppliers(entry);

        const auto pins = symbols(symbol, "Pins", "Pin");
        const auto shapes = symbols(symbol, "Shapes", "Shape");
        const auto groups = symbols(symbol, "Groups", "pt");
        std::unordered_set<std::int64_t> reserved;
        for (const auto& row : pins) reserve(reserved, row, "Group");
        for (const auto& row : shapes) reserve(reserved, row, "Group");
        const auto group_keys = xml_keys(groups.size(), 0, reserved);
        out.begin("Pins");
        for (const auto& row : pins) {
            inactive(row);
            const auto pad = std::max<std::int64_t>(0, selection(row, "Pad", use.pads));
            auto name = row.text("Name");
            if (const auto end = name.find(u'\0'); end != name.npos) {
                const auto severity = end + 1 == name.size() ? Severity::info : Severity::warning;
                notices.add("pin-name-terminator", "ELIXML ends the pin name at its first NUL character.", row,
                    "The complete name remains in the model and in ELI output.", severity);
                name.resize(end);
            }
            symbol_pin(row, center, pad, selection(row, "Group", group_keys), name);
        }
        out.end();
        out.begin("Shapes");
        for (const auto& shape : shapes) {
            inactive(shape);
            symbol_drawing(shape, center, selection(shape, "Group", group_keys));
        }
        out.end();
        ordered_groups(groups, group_keys, center);
        if (primary) {
            user_fields(entry);
            if (use.physical) {
                out.begin("Pattern");
                out.attribute("Style", physical_name(*use.physical));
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
        if (library.child_count("Categories")) {
            const auto categories = library.child("Categories");
            report_catalogue_keys(categories);
            catalog(categories, "Index");
        }
        const auto folder_count = subfolders(library);
        out.begin("Library");
        out.attribute("Type", "DipTrace-PatternLibrary");
        out.attribute("Version", profile.version);
        out.attribute("Units", unit_name(scale.unit()));
        out.begin("Categories"); out.end();
        pad_styles();
        out.begin("Patterns");
        for (auto& use : entries) if (use.physical) {
            XmlFootprintKeys keys(*use.pattern, reserved_pad_keys(use));
            footprint(*use.physical, keys, physical_name(*use.physical));
            use.pads = std::move(keys.objects[0]);
        }
        out.end();
        out.end();
        out.begin("Components");
        for (std::size_t index = 0; index < entries.size(); ++index) {
            const auto& use = entries[index];
            const auto folder = local_position(notices, use.entry, "Folder", 0, folder_count);
            out.begin("Component");
            out.attribute("Id", index);
            bool primary = true;
            for (const auto& symbol : use.entry.child("Parts").children("Part")) {
                part(symbol, use, primary, folder);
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
