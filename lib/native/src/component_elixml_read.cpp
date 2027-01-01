#include "component_input.hpp"
#include "component_xml_resources.hpp"
#include "xml_symbol_input.hpp"

#include <diptrace/component.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/query.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
using Node = LibraryImport::Node;

using namespace xml_symbol;
constexpr std::string_view entry_type = "LibraryComponent", part_type = "LibraryPart",
    pin_type = "LibraryPin", drawing_type = "LibrarySymbolDrawing", connection_type = "PatternInternalConnection";

struct Selection { Node node; std::int64_t key; };
struct Entry {
    Node owner, parts;
    std::optional<std::u16string> footprint;
    std::vector<Selection> pins;
    std::vector<std::array<std::int64_t, 2>> connections;
    std::int64_t folder = -1;
    std::size_t part_count = 0;
};
struct Symbol {
    Node node, pins, groups, drawings, model;
    bool primary;
    std::optional<geometry::Bounds> bounds = {};
    LibraryGroupKeys groups_by_key{};
    std::vector<ComponentGroupSelection> group_selections{};
    std::size_t group_count = 0, pin_count = 0, drawing_count = 0;
    std::vector<geometry::Point> points{};
    std::vector<std::u16string> lines{};
    std::optional<std::u16string> footprint{};
    std::vector<std::array<std::int64_t, 2>> connections{};
    std::int64_t category_key = -1;
    std::u16string category{};
    std::vector<XMLClassification> classifications{};
    XMLClassification classification{};
    xml_symbol::PinFont font{};
    void include(std::optional<geometry::Bounds> value) {
        if (value) bounds = bounds ? bounds->united(*value) : value;
    }
};

class Decoder final : private LibraryImport, public xml::Events {
    const XmlSource input_;
    const XmlInputContext& options_;
    std::vector<Frame> frames_;
    std::optional<Node> catalogue_, component_list_, folder_list_;
    ComponentSlots folders_;
    std::vector<Selection> symbol_folders_;
    std::vector<Entry> entries_;
    std::optional<Symbol> symbol_;
    std::vector<std::u16string> secondary_footprints_;
    LengthScale units_;
    bool physical_width_ = false, nested_ = false;
    bool catalogue_by_name_ = true;
    std::size_t skip_ = 0;

    void notice(std::string rule, std::string message, Severity severity = Severity::info) {
        const auto& d = options_.diagnostics;
        if (d.report) d.report->notices.push_back({std::move(rule), "elixml", std::move(message), {},
            "current data and available relationships retained", severity, Operation::import_, d.file, d.label});
    }
    Node one(Node owner, std::string_view kind) {
        const auto result = child(owner, kind);
        if (!result) throw std::logic_error("current component lacks a required collection");
        return *result;
    }
    double length(XMLFields& fields, std::string_view name, double fallback = 0.) {
        return units_.to_shared(fields.number(name, fallback));
    }
    geometry::Point point(XMLFields& fields) {
        return units_.from_xml({fields.required("X").number(), fields.required("Y").number()});
    }
    geometry::Point offset(XMLFields& fields, std::string_view x = "X", std::string_view y = "Y") {
        return units_.from_xml({fields.number(x, 0), fields.number(y, 0)});
    }
    void start_component() {
        const auto owner = append(entry_type, *component_list_, "Component");
        const auto parts = append("LibraryParts", owner, "Parts");
        (void)append("LibraryClassifications", owner, "Component_CategoryTypes");
        (void)append("UserFields", owner, "UserFields");
        (void)append("Suppliers", owner, "Suppliers", {{"PartNumber", u""}, {"Manufacturer", u""},
            {"Pattern", u""}, {"Supplier", u""}, {"Currency", u""}});
        entries_.push_back({owner, parts, {}, {}, {}, -1, 0});
    }
    void start_part() {
        auto& entry = entries_.back();
        const auto node = append_tree(new_part(u""), entry.parts, "Part");
        symbol_.emplace(Symbol{node, one(node, "Pins"), one(node, "Groups"),
            one(node, "Shapes"), one(node, "ModelBody"), entry.part_count++ == 0});
    }
    void finish_part(XMLFields& f) {
        auto& s = *symbol_;
        auto& entry = entries_.back();
        (void)f.integer("Id", 0);
        (void)length(f, "Width"); (void)length(f, "Height");
        auto name = f.has("Name") ? std::optional{f.text("Name", u"")} : std::nullopt;
        auto refdes = f.has("RefDes") ? std::optional{f.text("RefDes", u"")} : std::nullopt;
        read_component_symbol_header(*this, entry.owner, s.node, s.primary, std::move(name), std::move(refdes));
        const bool has_manufacturer = f.has("Manufacturer"), has_datasheet = f.has("Datasheet");
        auto manufacturer = f.text("Manufacturer", u""), datasheet = f.text("Datasheet", u"");
        const auto folder = f.integer("SubFolderIndex", -1);
        update(part_type, s.node, {{"PartType", choice(f, "PartType", part_types)},
            {"Type", choice(f, "Type", symbol_types)}, {"ShowNumbers", choice(f, "ShowNumbers", show)},
            {"Number1", f.integer("Int1", 0)}, {"Number2", f.integer("Int2", 0)},
            {"LockProperties", f.boolean("LockTypeChange", false)}, {"PartName", f.text("PartName", u"")},
            {"Value", f.text("Value", u"")}});
        if (s.primary) {
            update(entry_type, entry.owner, {{"Manufacturer", std::move(manufacturer)}, {"Datasheet", std::move(datasheet)}});
            entry.folder = folder;
            entry.footprint = std::move(s.footprint);
            entry.connections = std::move(s.connections);
        } else {
            if (folder >= 0) symbol_folders_.push_back({s.node, folder});
            if (has_manufacturer) update(part_type, s.node, {{"SymbolManufacturer", std::move(manufacturer)}});
            if (has_datasheet) update(part_type, s.node, {{"SymbolDatasheet", std::move(datasheet)}});
            if (s.footprint) secondary_footprints_.push_back(std::move(*s.footprint));
            if (!s.connections.empty())
                notice("secondary-internal-connections", "Removed internal connections from an inactive secondary footprint.", Severity::warning);
        }
        const auto active = s.primary ? std::optional{entry.owner} : std::nullopt;
        const auto rows = active ? child(*active, "Component_CategoryTypes") : std::nullopt;
        const auto adaptation = bind_xml_catalogue(*this, active, entry_type, *catalogue_, std::move(s.category), s.category_key,
                                                   rows, s.classifications, catalogue_by_name_);
        if (adaptation == XMLCatalogueAdaptation::omitted_unnamed_classifications)
            notice("unnamed-library-category", "XML import omits classification selections without a category name.", Severity::warning);
        else if (adaptation == XMLCatalogueAdaptation::normalized)
            notice("library-catalogue-normalization", "Normalized standalone XML catalogue selections.");
        bind_component_symbol_groups(*this, s.group_selections, s.groups_by_key, options_.diagnostics, "elixml");
        center_library_symbol(*this, s.node, s.bounds);
        symbol_.reset();
    }
    void read_group(Frame& frame) {
        auto& f = frame.fields; auto& s = *symbol_;
        const auto key = group_key(f, static_cast<std::int64_t>(s.group_count++), frame.at);
        (void)offset(f);
        const auto enabled = f.boolean("Enabled", true);
        std::optional<Node> group;
        if (enabled) group = append("PatternLocalGroup", s.groups, "pt");
        if (!index_library_group(s.groups_by_key, key, group)) throw xml::Error(frame.at, "duplicate group Id");
        if (!enabled) notice("local-group-normalization", "Removed an inactive local group; members remain ungrouped.");
    }
    void read_pin(XMLFields& f) {
        auto& s = *symbol_;
        (void)f.integer("Id", static_cast<std::int64_t>(s.pin_count++));
        const auto values = xml_symbol::read_pin_fields(f, units_, s.font);
        const auto node = append(pin_type, s.pins, "Pin", values);
        const auto pad = f.integer("PadId", -1), group = f.integer("Group", -1);
        if (pad > 0) entries_.back().pins.push_back({node, pad});
        if (group >= 0) s.group_selections.push_back({node, pin_type, group});
        const auto x = number(pin_type, node, "X"), y = number(pin_type, node, "Y");
        s.include(geometry::Bounds{x, y, x, y});
    }
    void read_drawing(Frame& frame) {
        auto& f = frame.fields; auto& s = *symbol_;
        (void)f.integer("Id", static_cast<std::int64_t>(s.drawing_count++));
        const auto kind = choice(f, "Type", drawing_types);
        const auto width = length(f, "LineWidth");
        const auto node = append(drawing_type, s.drawings, "Shape", {{"Type", kind},
            {"Enabled", true}, {"Locked", f.boolean("Locked", false)}});
        const auto vertices = append("Points", node, "Points_New");
        for (const auto p : s.points) (void)append("Point", vertices, "pt", {{"X", p.x}, {"Y", p.y}});
        s.include(symbol_drawing_bounds(kind, s.points));
        const auto lines = append("TextLines", node, "TextLine");
        if (kind == 10) {
            for (auto& line : s.lines) (void)append("TextLine", lines, "pt", {{"Text", std::move(line)}});
            update(drawing_type, node, text_fields(f, units_, physical_width_));
        } else {
            if (f.has("Lines")) throw xml::Error(frame.at, "only symbol text can contain text lines");
            update(drawing_type, node, {{"PenWidth", width}});
        }
        const auto group = f.integer("Group", -1);
        if (group >= 0) s.group_selections.push_back({node, drawing_type, group});
    }
    void bind_pad(Node node, std::string_view type, std::string_view role,
                  std::int64_t key, const ComponentXmlAttachment* attachment) {
        if (attachment) {
            const auto found = attachment->pads.find(key);
            if (found != attachment->pads.end() && found->second) {
                resolve(node, role, *found->second);
                return;
            }
        }
        update(type, node, {{std::string(role), UnresolvedReference{{{"Index", key}}}}});
        if (role != "Pad")
            notice("unresolved-local-reference", "An internal connection pad is unavailable.", Severity::warning);
    }
    bool attach(const LibraryXMLHeader& header) {
        std::vector<ComponentXmlAttachment> attachments;
        for (const auto& entry : entries_) if (entry.footprint) {
            auto& request = attachments.emplace_back(ComponentXmlAttachment{entry.owner, *entry.footprint, {}});
            for (const auto& pin : entry.pins) request.pads.try_emplace(pin.key);
            for (const auto& pair : entry.connections)
                if (pair[0] > 0 && pair[1] > 0) {
                    request.connected = true;
                    request.pads.try_emplace(pair[0]); request.pads.try_emplace(pair[1]);
                }
        }
        if (!nested_ && (!attachments.empty() || !secondary_footprints_.empty()))
            throw std::invalid_argument("unavailable XML pattern style");
        const bool derive_missing_group_axes = nested_ && read_component_xml_attachments(
            input_, *this, header, attachments, secondary_footprints_, options_.diagnostics);
        auto next = attachments.begin();
        for (const auto& entry : entries_) {
            const auto* request = entry.footprint ? &*next++ : nullptr;
            for (const auto& pin : entry.pins) bind_pad(pin.node, pin_type, "Pad", pin.key, request);
            (void)bind_component_slot(*this, entry.owner, entry_type, "Folder", entry.folder, folders_);
            auto pattern = child(entry.owner, "Pattern");
            for (const auto& pair : entry.connections) {
                if (pair[0] <= 0 || pair[1] <= 0) {
                    notice("unassigned-internal-connection", "Removed an internal connection with an unassigned endpoint.");
                    continue;
                }
                if (!pattern) pattern = append_tree(new_pattern(), entry.owner, "Pattern");
                const auto link = append(connection_type, one(*pattern, "InternalConnections"), "IntCon");
                bind_pad(link, connection_type, "Pad1", pair[0], request);
                bind_pad(link, connection_type, "Pad2", pair[1], request);
            }
        }
        return derive_missing_group_axes;
    }

public:
    Decoder(XmlSource bytes, const XmlInputContext& options)
        : LibraryImport(component::schema(), component_import_prototype), input_(bytes), options_(options) {}
    Document decode() {
        const auto root = append("ComponentDocument");
        const auto library = append("ComponentLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
        constexpr std::string_view deferred[]{"Components", "SubFolders", "Library"};
        const auto resources = read_library_xml_resources(input_, *this, library, new_pattern(),
            {"DipTrace-ComponentLibrary", "elixml", deferred, vocabulary, options_.diagnostics, true});
        const auto profile = component_xml_profile(resources.header.version.value_or(""));
        physical_width_ = profile.physical_font_width;
        catalogue_by_name_ = profile.catalogue_by_name;
        units_ = LengthScale(resources.header.units);
        catalogue_ = resources.categories;
        update("ComponentLibrary", library, {{"Name", resources.header.name}, {"Hint", resources.header.hint}});
        if (!resources.pad_styles.empty()) throw std::invalid_argument("pad styles belong in the embedded pattern library");
        folder_list_ = append("Subfolders", library, "Subfolders");
        component_list_ = append("LibraryComponents", library, "Components");
        input_.parse(*this);
        for (const auto& [part, folder] : symbol_folders_)
            (void)bind_component_slot(*this, part, part_type, "SymbolFolder", folder, folders_);
        const auto derive_missing_group_axes = attach(resources.header);
        if (profile.catalogue_by_name)
            normalize_library_xml_catalogue(*this, resources.categories, options_.diagnostics, "elixml");
        auto document = finish();
        if (derive_missing_group_axes) {
            for (auto group : select(document.root(), "Library/Components/Component/Pattern/Pattern_Groups/pt")) {
                if (!group.has("Position")) continue;
                const auto position = std::get<Tuple>(group.get("Position"));
                if (std::holds_alternative<Null>(position[0]) || std::holds_alternative<Null>(position[1]))
                    group.set("Position", Tuple{group.number("X"), group.number("Y")});
            }
        }
        report_component_references(document, options_.diagnostics, "elixml");
        return document;
    }

    void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) override {
        if (skip_) { ++skip_; return; }
        if (frames_.empty()) {
            if (name != "Library") throw xml::Error(at, "expected a component Library");
            frames_.emplace_back(Element::root, name, std::span<const xml::Attribute>{}, at);
            return;
        }
        auto& parent = frames_.back();
        const auto single = [&](Element child, std::string_view canonical = {}) {
            parent.fields.claim(canonical.empty() ? name : canonical, at);
            frames_.emplace_back(child, name, attrs, at);
        };
        const auto repeated = [&](Element child) { frames_.emplace_back(child, name, attrs, at); };
        switch (parent.element) {
        case Element::root:
            if (name == "PadStyles") throw xml::Error(at, "pad styles belong in the embedded pattern library");
            if (name == "SubFolders") { single(Element::folders); return; }
            if (name == "Components") { single(Element::components); return; }
            nested_ |= name == "Library";
            skip_ = 1;
            return;
        case Element::components:
            if (name == "Component") { start_component(); repeated(Element::component); return; }
            break;
        case Element::component:
            if (name == "Part") { start_part(); repeated(Element::part); return; }
            repeated(Element::scalar); return;
        case Element::folders:
            if (name == "Item") { repeated(Element::folder); return; }
            break;
        default:
            if (symbol_) {
                const auto child = symbol_child(parent, name, at);
                if (child == Element::classification) symbol_->classification = {};
                if (child == Element::pin) symbol_->font = {};
                if (child == Element::drawing) {
                    symbol_->points.clear();
                    symbol_->lines.clear();
                }
                repeated(child);
                return;
            }
            break;
        }
        throw xml::Error(at, "unexpected component XML element: " + std::string(name));
    }

    void end(std::string_view, xml::Position at) override {
        if (skip_) { --skip_; return; }
        auto& frame = frames_.back();
        auto& f = frame.fields;
        switch (frame.element) {
        case Element::scalar: {
            auto& parent = frames_[frames_.size() - 2];
            parent.fields.insert(frame.tag, std::move(frame.text), xml_content_role(vocabulary, parent.tag, frame.tag), frame.at);
            break;
        }
        case Element::component:
            (void)f.integer("Id", 0);
            if (!entries_.back().part_count) throw xml::Error(at, "component library entry has no parts");
            break;
        case Element::folder:
            folders_.push_back(append("LibrarySubfolder", folder_list_, "Folder", {{"Name", unicode::from_utf8(frame.text)}}));
            break;
        case Element::part: finish_part(f); break;
        case Element::origin: {
            const auto origin = offset(f);
            update(part_type, symbol_->node, {{"Origin_X", origin.x}, {"Origin_Y", origin.y}});
            break;
        }
        case Element::spice:
            update(part_type, symbol_->node, {{"ModelType", choice(f, "Type", spice_types)}, {"ModelString", f.text("Model", u"")}});
            break;
        case Element::model_line:
            (void)append("ModelLine", symbol_->model, "Line", {{"Text", unicode::from_utf8(frame.text)}});
            break;
        case Element::category:
            symbol_->category = f.text("Name", u""); symbol_->category_key = f.integer("Index", -1);
            break;
        case Element::classification:
            if (!f.has("Type")) throw xml::Error(at, "classification requires Type");
            symbol_->classifications.push_back(std::move(symbol_->classification));
            break;
        case Element::type_name:
            symbol_->classification.name = unicode::from_utf8(frame.text);
            symbol_->classification.key = f.integer("Index", -1);
            break;
        case Element::subtype_name:
            symbol_->classification.subtype = unicode::from_utf8(frame.text);
            symbol_->classification.subkey = f.integer("Index", -1);
            break;
        case Element::suppliers: {
            std::vector<NamedValue> supplier;
            for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"})
                supplier.push_back({name, f.text(name, u"")});
            if (symbol_->primary) update("Suppliers", one(entries_.back().owner, "Suppliers"), supplier);
            break;
        }
        case Element::user: {
            constexpr std::string_view types[]{"Text", "Link"};
            auto name = f.text("Name", u""), value = f.text("Text", u"");
            const auto type = choice(f, "Type", types);
            const auto owner = symbol_->primary ? entries_.back().owner : symbol_->node;
            auto fields = child(owner, "UserFields");
            if (!fields) fields = append("UserFields", owner, "UserFields");
            (void)append("UserField", *fields, "UserField",
                {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", type}});
            break;
        }
        case Element::group: read_group(frame); break;
        case Element::pin: read_pin(f); break;
        case Element::pin_font: {
            symbol_->font = xml_symbol::read_pin_font(f, units_, physical_width_);
            break;
        }
        case Element::drawing: read_drawing(frame); break;
        case Element::point: symbol_->points.push_back(point(f)); break;
        case Element::line: symbol_->lines.push_back(unicode::from_utf8(frame.text)); break;
        case Element::attachment: symbol_->footprint = f.required("Style").text(); break;
        case Element::connection:
            symbol_->connections.push_back({f.required("X").integer(), f.required("Y").integer()});
            break;
        default: break;
        }
        f.finish();
        frames_.pop_back();
    }
    void text(std::string_view content, xml::Position at) override {
        if (skip_ || frames_.empty()) return;
        collect_text(frames_.back(), content, at);
    }
    void comment(std::string_view, xml::Position at) override {
        if (!skip_ && !frames_.empty()) throw xml::Error(at, "unsupported comment inside a component library");
    }
    void instruction(std::string_view, std::string_view, xml::Position at) override {
        if (!skip_ && !frames_.empty()) throw xml::Error(at, "unsupported instruction inside a component library");
    }
};
} // namespace

std::span<const std::array<int, 2>> xml_read_families() { return component_xml_input_families_query(); }

Document read_elixml(detail::XmlSource input, const XmlInputContext& context) {
    try { return Decoder(input, context).decode(); }
    catch (const std::exception& error) {
        const auto& d = context.diagnostics;
        if (d.report) d.report->notices.push_back({"import-failed", "elixml", error.what(), {}, "",
            Severity::error, Operation::import_, d.file, d.label});
        throw;
    }
}

Document read_elixml(std::span<const std::uint8_t> input, const XmlInputContext& context) {
    return read_elixml(detail::XmlSource(input), context);
}
Document read_elixml(std::string_view input, const XmlInputContext& context) {
    return read_elixml(std::span{reinterpret_cast<const std::uint8_t*>(input.data()), input.size()}, context);
}
} // namespace diptrace::component
