#include "asc_footprint_input.hpp"
#include "component_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <array>
#include <limits>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_revisions.inc"

constexpr auto entry_type = "LibraryComponent";
constexpr auto part_type = "LibraryPart";
constexpr auto pin_type = "LibraryPin";
constexpr auto shape_type = "LibrarySymbolDrawing";

class Decoder : private AscFootprintInput {
    struct PendingPin { Node source; std::int64_t pad; };
    struct Symbol {
        std::vector<ComponentGroupSelection> members;
        LibraryGroupKeys groups;
        std::optional<geometry::Bounds> bounds;
        void include(std::optional<geometry::Bounds> value) {
            if (value) bounds = bounds ? bounds->united(*value) : value;
        }
    };
    struct Entry { Category category; std::int64_t folder = -1; };

    std::optional<Node> catalogue_;
    std::vector<Entry> entries_;
    ComponentSlots folders_;
    std::vector<std::pair<Node, std::int64_t>> symbol_folders_;
    std::vector<PendingPin> pin_links_;

    void pins(Node part, Symbol& symbol) {
        const auto collection = append("LibraryPins", part, "Pins");
        std::int64_t ordinal = 0;
        while (more()) {
            input.begin(u"Pin");
            if (input.integer() != ordinal++) error("symbol pin indices must be consecutive from zero");
            const auto x = real(), y = real();
            RecordInit draft{pin_type, {{"X", x}, {"Y", y}}, {}};
            std::int64_t pad = -1, group = -1;
            bool enabled = true;
            Seen seen;
            while (more()) {
                const auto name = open(&seen);
                if (name == u"Number") pad = input.integer();
                else if (name == u"Group") group = input.integer();
                else {
                    auto key = name == u"PinNamexShift" ? "PinNameXShift" : ascii(name);
                    auto value = scalar(pin_type, key);
                    if (name == u"Enabled") enabled = std::get<bool>(value);
                    put(draft, std::move(key), std::move(value));
                }
                input.end();
            }
            input.end();
            required(seen, {u"Enabled", u"Number", u"Group", u"PinNamexShift"});
            const auto node = append_tree(draft, collection, "Pin");
            if (pad > 0) pin_links_.push_back({node, pad});
            if (group >= 0) symbol.members.push_back({node, pin_type, group});
            if (enabled) symbol.include(geometry::Bounds{x, y, x, y});
        }
        input.end();
    }

    RecordInit lines() {
        RecordInit result{"TextLines", {}, {}};
        while (more()) {
            input.begin(u"pt");
            auto text = std::u16string(input.text());
            input.end();
            result.children.push_back({"pt", {"TextLine", {{"Text", std::move(text)}}, {}}});
        }
        input.end();
        return result;
    }

    void drawings(Node part, Symbol& symbol) {
        const auto collection = append("LibrarySymbolDrawings", part, "Shapes");
        std::int64_t ordinal = 0;
        while (more()) {
            input.begin(u"Shape");
            if (input.integer() != ordinal++) error("symbol drawing indices must be consecutive from zero");
            RecordInit draft{shape_type, {}, {}};
            RecordInit vertices{"Points", {}, {}};
            std::optional<asc::Reader> legacy_points;
            std::optional<RecordInit> text_lines;
            std::u16string old_line;
            std::int64_t kind = 0, group = -1;
            bool enabled = true, locked = false;
            Seen seen;
            while (more()) {
                const auto name = open(&seen);
                if (name == u"Points") {
                    legacy_points = input;
                    discard_points();
                    continue;
                }
                if (name == u"Points_New") {
                    legacy_points.reset();
                    vertices = point_rows(false);
                    continue;
                }
                if (name == u"TextLines" || name == u"TextLine") {
                    if (text_lines) error("duplicate symbol text line collection");
                    text_lines = lines();
                    continue;
                }
                if (name == u"Name") old_line = input.text();
                else if (name == u"Orientation") (void)input.integer();
                else if (name == u"ShowPart" || name == u"MarkingGenerated") (void)input.boolean();
                else if (name == u"Group") group = input.integer();
                else if (name == u"FontType") put(draft, "UserField", input.integer());
                else {
                    auto key = name == u"Width" ? "PenWidth" : ascii(name);
                    auto value = scalar(shape_type, key);
                    if (name == u"Enabled") enabled = std::get<bool>(value);
                    if (name == u"Locked") locked = std::get<bool>(value);
                    if (name == u"Type") kind = std::get<std::int64_t>(value);
                    put(draft, std::move(key), std::move(value));
                }
                input.end();
            }
            input.end();
            required(seen, {u"Enabled", u"Type", u"Group"});
            // Both tables select the same drawing points. Revisit the old table only if it won.
            if (legacy_points && kind > 0) {
                auto next = input;
                input = std::move(*legacy_points);
                vertices = point_rows(false);
                input = std::move(next);
                if (kind == 10 && vertices.children.size() > 1) vertices.children.resize(1);
            }
            if (!text_lines) {
                text_lines = RecordInit{"TextLines", {}, {}};
                if (!old_line.empty()) text_lines->children.push_back({"pt", {"TextLine", {{"Text", std::move(old_line)}}, {}}});
            }
            const auto has_text = [](const auto& line) {
                return !std::get<std::u16string>(line.record.values.front().value).empty();
            };
            if (!enabled && kind == 0 && !locked && group < 0 && vertices.children.empty() &&
                std::ranges::none_of(text_lines->children, has_text)) continue;
            if (!enabled) put(draft, "Locked", locked);
            if (kind == 10) {
                std::erase_if(draft.values, [](const auto& item) { return item.name == "PenWidth"; });
                if (!seen.contains(u"FontMono")) put(draft, "FontMono", false);
            } else {
                std::erase_if(draft.values, [](const auto& item) {
                    if (item.name == "FontName") return std::get<std::u16string>(item.value).empty();
                    if (item.name == "FontColor") return std::get<std::int64_t>(item.value) == 0;
                    return item.name != "Enabled" && item.name != "Locked" && item.name != "Type" && item.name != "PenWidth";
                });
                if (enabled) {
                    std::vector<geometry::Point> points;
                    points.reserve(vertices.children.size());
                    for (const auto& v : vertices.children)
                        points.push_back({std::get<double>(v.record.values[0].value), std::get<double>(v.record.values[1].value)});
                    symbol.include(symbol_drawing_bounds(kind, points));
                }
            }
            draft.children.push_back({"Points_New", std::move(vertices)});
            if (kind != 10 && text_lines->children.size() == 1 && std::get<std::u16string>(
                    text_lines->children.front().record.values.front().value).empty()) text_lines->children.clear();
            draft.children.push_back({"TextLine", std::move(*text_lines)});
            const auto node = append_tree(draft, collection, "Shape");
            if (group >= 0) symbol.members.push_back({node, shape_type, group});
        }
        input.end();
    }

    void symbol_groups(Node part, Symbol& symbol) {
        const auto collection = append("PatternLocalGroups", part, "Groups");
        while (more()) {
            input.begin(u"pt");
            const auto enabled = input.boolean();
            const auto key = input.integer();
            (void)real();
            (void)real();
            input.end();
            std::optional<Node> group;
            if (enabled) group = append("PatternLocalGroup", collection, "pt", {{"Enabled", true}});
            index_library_group(symbol.groups, key, group);
        }
        input.end();
    }

    void model_body(Node part) {
        const auto model_lines = append("ModelBody", part, "ModelBody");
        const bool nested = input.next_kind() == asc::Kind::open;
        while (more()) {
            if (nested) input.begin(u"Line");
            auto value = std::u16string(input.text());
            if (nested) input.end();
            (void)append("ModelLine", model_lines, "Line", {{"Text", std::move(value)}});
        }
        input.end();
    }

    void read_part(Node parts, Entry& entry, bool primary) {
        const auto owner = primary ? std::optional{entry.category.owner} : std::nullopt;
        auto name = std::u16string(input.text()), refdes = std::u16string(input.text());
        const auto part = append(part_type, parts, "Part");
        read_component_symbol_header(*this, entry.category.owner, part, primary, std::move(name), std::move(refdes));
        Symbol symbol;
        Seen seen;
        while (more()) {
            const auto field_name = open(&seen);
            if (field_name == u"Pins") pins(part, symbol);
            else if (field_name == u"Shapes") drawings(part, symbol);
            else if (field_name == u"Groups") symbol_groups(part, symbol);
            else if (field_name == u"Layers") layers(true);
            else if (field_name == u"ModelBody") model_body(part);
            else if (field_name == u"Suppliers") suppliers(owner, true);
            else if (field_name == u"CategoryTypes") classifications(owner, "Component_CategoryTypes", &entry.category);
            else if (field_name == u"UserFields") users(primary ? entry.category.owner : part, primary);
            else {
                if (field_name == u"Width" || field_name == u"Height") (void)real();
                else if (field_name == u"Datasheet" || field_name == u"Manufacturer")
                    read_component_symbol_description(*this, entry.category.owner, part, primary,
                        field_name == u"Datasheet" ? "Datasheet" : "Manufacturer", std::u16string(input.text()));
                else if (field_name == u"OriginX") field(part_type, part, "Origin_X");
                else if (field_name == u"OriginY") field(part_type, part, "Origin_Y");
                else if (field_name == u"SubfolderIndex") {
                    const auto folder = input.integer();
                    if (primary) entry.folder = folder;
                    else if (folder >= 0) symbol_folders_.emplace_back(part, folder);
                } else if (field_name == u"CategoryName") {
                    const auto label = input.text();
                    if (primary) entry.category.name = label;
                } else if (field_name == u"CategoryIndex") {
                    const auto key = input.integer();
                    if (primary) entry.category.key = key;
                } else if (field_name == u"Verification") {
                    Tuple flags;
                    for (int i = 0; i < 7; ++i) flags.emplace_back(input.boolean());
                    update(part_type, part, {{"Verification", std::move(flags)}});
                } else field(part_type, part, ascii(field_name));
                input.end();
            }
        }
        input.end();
        required(seen, {u"Pins", u"Shapes", u"Groups", u"Layers", u"ModelBody", u"Verification",
            u"OriginX", u"OriginY", u"CategoryName", u"CategoryIndex", u"CategoryTypes"});
        bind_component_symbol_groups(*this, symbol.members, symbol.groups, diagnostics_, "asc");
        center_library_symbol(*this, part, symbol.bounds);
    }

    void component_entry(Node collection) {
        const auto owner = append(entry_type, collection, "Component");
        const auto parts = append("LibraryParts", owner, "Parts");
        Entry entry{{owner, {}, -1, {}}};
        bool primary = true, saw_pattern = false;
        pin_links_.clear();
        while (more()) {
            const auto name = open();
            if (name == u"Part") {
                read_part(parts, entry, primary);
                primary = false;
            } else if (name == u"Pattern" && !saw_pattern) {
                (void)footprint(owner);
                saw_pattern = true;
            } else error("unexpected component entry record: " + ascii(name));
        }
        input.end();
        if (primary || !saw_pattern) error("component entry requires a part and a footprint record");
        for (const auto& link : pin_links_) (void)bind_component_slot(*this, link.source, pin_type, "Pad", link.pad, pads, 1);
        if (!child(owner, "UserFields")) (void)append("UserFields", owner, "UserFields");
        if (!child(owner, "Suppliers")) (void)append("Suppliers", owner, "Suppliers");
        entries_.push_back(std::move(entry));
    }

public:
    Decoder(asc::Reader source, const Diagnostics& diagnostics)
        : AscFootprintInput(std::move(source), component::schema(), component_import_prototype, true, diagnostics) {}

    Document decode() {
        input.begin(u"Source");
        if (input.text() != u"DipTrace-ElementLibrary") throw UnsupportedFileError("not a component ASC library", "component", "asc");
        const auto revision = input.integer();
        input.end();
        const auto versions = asc_read_versions();
        if (std::find(versions.begin(), versions.end(), revision) == versions.end()) {
            const auto version = revision >= std::numeric_limits<int>::min() && revision <= std::numeric_limits<int>::max()
                ? FormatVersion{static_cast<int>(revision)} : FormatVersion{std::to_string(revision)};
            throw UnsupportedFileError("component ASC revision is not supported", "component", "asc", version, "version");
        }
        input.begin(u"Library");
        const auto root = append("ComponentDocument");
        const auto library = append("ComponentLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
        Seen seen;
        while (more()) {
            const auto start = input;
            const auto name = open(&seen);
            if (name == u"Categories") {
                input = start;
                catalogue_ = read_categories(input, output, library);
            } else if (name == u"Subfolders") {
                const auto folders = append("Subfolders", library, "Subfolders");
                while (more()) {
                    input.begin(u"Subfolder");
                    auto value = std::u16string(input.text());
                    input.end();
                    folders_.push_back(append("LibrarySubfolder", folders, "Folder", {{"Name", std::move(value)}}));
                }
                input.end();
            } else if (name == u"Components") {
                const auto collection = append("LibraryComponents", library, "Components");
                while (more()) {
                    input.begin(u"Component");
                    component_entry(collection);
                }
                input.end();
            } else {
                if (name != u"Name" && name != u"Hint") error("unexpected component library field");
                field("ComponentLibrary", library, ascii(name));
                input.end();
            }
        }
        input.end();
        required(seen, {u"Name", u"Hint", u"Categories", u"Subfolders", u"Components"});
        if (input.begin()) error("unexpected record after component library");
        input.finish();
        for (auto& entry : entries_) {
            resolve_category(entry.category, catalogue_, entry_type);
            (void)bind_component_slot(*this, entry.category.owner, entry_type, "Folder", entry.folder, folders_);
        }
        for (const auto& [part, folder] : symbol_folders_)
            (void)bind_component_slot(*this, part, part_type, "SymbolFolder", folder, folders_);
        output.erase_closed_subtrees(unallocated_footprints);
        return finish();
    }
};
} // namespace

std::span<const int> asc_read_versions() { return component_asc_input_versions; }

Document read_asc(std::u16string_view input, const AscInputContext& context) {
    return read_asc(asc::Reader(input), context);
}
Document read_asc(asc::Reader input, const AscInputContext& context) {
    try {
        auto document = Decoder(std::move(input), context.diagnostics).decode();
        report_component_references(document, context.diagnostics, "asc");
        return document;
    }
    catch (const std::exception& error) {
        if (auto* report = context.diagnostics.report)
            report->notices.push_back({"import-failed", "asc", error.what(), {}, "", Severity::error, Operation::import_,
                context.diagnostics.file, context.diagnostics.label});
        throw;
    }
}
} // namespace diptrace::component
