#include "xml_grid_input.hpp"
#include "schematic_xml_library.hpp"
#include "schematic_xml_placement.hpp"
#include "schematic_xml_drawings.hpp"
#include "schematic_xml_topology.hpp"
#include "schematic_group_geometry.hpp"
#include "schematic_route_import.hpp"
#include "schematic_schema.hpp"
#include "schematic_simulation_layout.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/schematic.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <unordered_map>

namespace diptrace::detail {
namespace {

#include "generated/schematic_xml_vocabulary.inc"

constexpr XMLVocabulary vocabulary{{number_attributes}, {boolean_attributes},
    {{}, number_content}, {boolean_content}};

enum class Tag {
    scalar, source, components_library, patterns_library, schematic,
    sheets_settings, sheets, sheet, border, settings, markings, label, user_labels, user_label,
    grid, origin, widths, bus_connections, pin_numbers, net_name, erc, net_classes, net_class,
    project, folders, libraries, folder, library, cache_count, simulator, argument_group, option_group, argument,
    tables, groups, group, nets, buses, route_owner, wires, wire, vertices, vertex,
    net_members, net_member, bus_members, bus_member, connectors, connector, pairs, pair, signals, signal,
    drawings, drawing, drawing_points, drawing_point, drawing_lines, drawing_line, picture_path,
    library_resource, library_patterns, library_folders, library_folder, cached_components, cached_component,
    placed_components, placed_part, placed_path, placed_marking, placed_users, placed_user, placed_pins, placed_pin,
    placed_category, placed_classifications, placed_classification, placed_type, placed_subtype
};

struct Child {
    Tag parent;
    std::string_view name;
    Tag tag;
    bool repeated = false;
};

constexpr Child children[]{
    {Tag::source, "Library", Tag::components_library},
    {Tag::source, "Schematic", Tag::schematic},
    {Tag::components_library, "Library", Tag::patterns_library},
    {Tag::components_library, "Components", Tag::cached_components},
    {Tag::cached_components, "Component", Tag::cached_component, true},
    {Tag::components_library, "Categories", Tag::library_resource},
    {Tag::components_library, "SubFolders", Tag::library_folders},
    {Tag::library_folders, "Item", Tag::library_folder, true},
    {Tag::patterns_library, "PadStyles", Tag::library_resource},
    {Tag::patterns_library, "Patterns", Tag::library_patterns},
    {Tag::patterns_library, "Categories", Tag::library_resource},
    {Tag::schematic, "SheetSettings", Tag::sheets_settings},
    {Tag::schematic, "Settings", Tag::settings},
    {Tag::schematic, "ProjectLibs", Tag::project},
    {Tag::schematic, "DesignCache", Tag::cache_count},
    {Tag::schematic, "NetClasses", Tag::net_classes},
    {Tag::schematic, "ERC", Tag::erc},
    {Tag::schematic, "Components", Tag::placed_components},
    {Tag::placed_components, "Part", Tag::placed_part, true},
    {Tag::placed_part, "LibPath", Tag::placed_path},
    {Tag::placed_part, "RefDesMarking", Tag::placed_marking},
    {Tag::placed_part, "NameMarking", Tag::placed_marking},
    {Tag::placed_part, "ValueMarking", Tag::placed_marking},
    {Tag::placed_part, "ManufacturerMarking", Tag::placed_marking},
    {Tag::placed_part, "DatasheetMarking", Tag::placed_marking},
    {Tag::placed_part, "Pins", Tag::placed_pins},
    {Tag::placed_pins, "Pin", Tag::placed_pin, true},
    {Tag::placed_part, "AddFields", Tag::placed_users},
    {Tag::placed_users, "AddField", Tag::placed_user, true},
    {Tag::placed_part, "Category", Tag::placed_category},
    {Tag::placed_category, "CategoryTypes", Tag::placed_classifications},
    {Tag::placed_classifications, "CategoryType", Tag::placed_classification, true},
    {Tag::placed_classification, "Type", Tag::placed_type},
    {Tag::placed_classification, "SubType", Tag::placed_subtype},
    {Tag::schematic, "Simulator", Tag::simulator},
    {Tag::schematic, "Tables", Tag::tables},
    {Tag::schematic, "Groups", Tag::groups},
    {Tag::schematic, "Nets", Tag::nets},
    {Tag::schematic, "Buses", Tag::buses},
    {Tag::schematic, "BusConnectors", Tag::connectors},
    {Tag::schematic, "DifferentialPairs", Tag::pairs},
    {Tag::schematic, "Shapes", Tag::drawings},
    {Tag::drawings, "Shape", Tag::drawing, true},
    {Tag::drawing, "Points", Tag::drawing_points},
    {Tag::drawing_points, "Point", Tag::drawing_point, true},
    {Tag::drawing, "TextLines", Tag::drawing_lines},
    {Tag::drawing_lines, "TextLine", Tag::drawing_line, true},
    {Tag::drawing, "PictureFile", Tag::picture_path},
    {Tag::nets, "Net", Tag::route_owner, true},
    {Tag::buses, "Bus", Tag::route_owner, true},
    {Tag::connectors, "BusConnector", Tag::connector, true},
    {Tag::pairs, "DifferentialPair", Tag::pair, true},
    {Tag::route_owner, "Wires", Tag::wires},
    {Tag::route_owner, "Pins", Tag::net_members},
    {Tag::route_owner, "Nets", Tag::bus_members},
    {Tag::wires, "Wire", Tag::wire, true},
    {Tag::wire, "Points", Tag::vertices},
    {Tag::vertices, "Point", Tag::vertex, true},
    {Tag::net_members, "Item", Tag::net_member, true},
    {Tag::bus_members, "Net", Tag::bus_member, true},
    {Tag::groups, "Group", Tag::group, true},
    {Tag::sheets_settings, "Sheets", Tag::sheets},
    {Tag::sheets, "Sheet", Tag::sheet, true},
    {Tag::sheet, "BorderZones", Tag::border},
    {Tag::settings, "Markings", Tag::markings},
    {Tag::settings, "Grid", Tag::grid},
    {Tag::settings, "Origin", Tag::origin},
    {Tag::settings, "LineWidth", Tag::widths},
    {Tag::settings, "BusConnections", Tag::bus_connections},
    {Tag::settings, "PinNumbers", Tag::pin_numbers},
    {Tag::settings, "NetName", Tag::net_name},
    {Tag::markings, "RefDesGlobal", Tag::label},
    {Tag::markings, "NameGlobal", Tag::label},
    {Tag::markings, "ValueGlobal", Tag::label},
    {Tag::markings, "ManufacturerGlobal", Tag::label},
    {Tag::markings, "DatasheetGlobal", Tag::label},
    {Tag::markings, "AddFieldsGlobal", Tag::user_labels},
    {Tag::user_labels, "AddField", Tag::user_label, true},
    {Tag::net_classes, "NetClass", Tag::net_class, true},
    {Tag::project, "Folders", Tag::folders},
    {Tag::project, "Libs", Tag::libraries},
    {Tag::folders, "Folder", Tag::folder, true},
    {Tag::libraries, "Lib", Tag::library, true},
    {Tag::simulator, "Signals", Tag::signals},
    {Tag::signals, "Signal", Tag::signal, true},
    {Tag::argument_group, "Item", Tag::argument, true},
};

constexpr std::string_view label_names[]{"Common", "Show", "Hide"};
constexpr std::string_view alignments[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};

struct Frame {
    Tag tag;
    std::string name;
    XMLFields fields;
    xml::Position position;
    std::string text{};

    void require(std::string_view name) const {
        if (!fields.has(name)) throw xml::Error(position, "missing XML element: " + std::string(name));
    }
};

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> names,
                    std::int64_t fallback = 0) {
    if (const auto value = fields.take(name)) return value->choice(names);
    return fallback;
}

double font_size(XMLFields& fields, double fallback = 6., std::string_view legacy = "FontSize") {
    const auto size = fields.number(legacy, fallback);
    return fields.number("FontSizeFloat", size);
}

class Decoder final : public xml::Events {
    using Node = LibraryImport::Node;
    struct Design {
        Node root, schematic, settings, pages, net_classes, user_labels, folders, libraries;
    };
    struct Signal { Node row; std::int64_t kind, key; };
    LibraryImport rows_{schematic::schema(), schematic_import_prototype};
    const Diagnostics& diagnostics_;
    XmlSource input_;
    std::optional<Design> design_;
    LengthScale units_;
    std::vector<Frame> stack_;
    std::optional<Node> page_, simulator_;
    std::vector<Node> pages_, page_titles_;
    std::unordered_map<std::int64_t, Node> sheet_keys_, class_keys_, group_keys_;
    std::vector<std::u16string> simulator_items_;
    std::int64_t ground_key_ = -1;
    std::vector<Signal> signals_;
    std::optional<XmlGridInput> grid_;
    std::vector<XmlGridInput::TableLocation> table_locations_;
    std::optional<SchematicXmlTopology> topology_;
    std::optional<SchematicXmlDrawings> drawings_;
    std::optional<SchematicXmlLibrary> library_;
    bool current_defaults_ = false;
    std::optional<SchematicXmlPlacement> placement_;
    XMLClassification placed_classification_;
    std::size_t resource_depth_ = 0;
    std::int64_t cache_count_ = 0;

public:
    explicit Decoder(const Diagnostics& diagnostics) : diagnostics_(diagnostics) {}

    Document decode(XmlSource input) {
        input_ = input;
        input_.parse(*this);
        auto document = rows_.finish();
        const auto schematic = document.root().child("Schematic");
        modernize_imported_net_routes(schematic, "dchxml", diagnostics_, RouteVisibility::saved);
        for (auto group : schematic.child("Groups").children("Group")) {
            if (const auto origin = schematic_group_origin(group.incoming()))
                group.update({{"X", origin->x}, {"Y", origin->y}});
        }
        return document;
    }

private:
    void start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) override {
        if (resource_depth_) { ++resource_depth_; return; }
        if (auto* pattern = current_pattern()) return pattern->start(name, attributes, at);
        if (auto* symbol = current_symbol()) return symbol->start(name, attributes, at);
        if (grid_) return grid_->start(name, attributes, at);
        if (stack_.empty()) {
            if (name != "Source") throw UnsupportedFileError("not a schematic XML document", {}, "dchxml");
            XMLFields fields(attributes, vocabulary, name, at);
            start_document(fields);
            stack_.push_back({Tag::source, std::string(name), std::move(fields), at});
            return;
        }
        auto& parent = stack_.back();
        if (parent.tag == Tag::library_patterns) {
            if (name != "Pattern") throw xml::Error(at, "expected a schematic library pattern");
            library_->open_pattern();
            return library_->current_pattern()->start(name, attributes, at);
        }
        if (parent.tag == Tag::cached_component && name == "Part") {
            library_->open_symbol(at);
            return library_->current_symbol()->start(name, attributes, at);
        }
        if (parent.tag == Tag::cached_components && name != "Component")
            throw xml::Error(at, "expected a schematic library component");
        if (parent.tag == Tag::scalar || parent.tag == Tag::argument || parent.tag == Tag::drawing_line
                || parent.tag == Tag::library_folder)
            throw xml::Error(at, "unexpected XML child in " + parent.name);

        if (parent.tag == Tag::sheet) {
            const auto title = std::ranges::find(title_blocks, name);
            if (title != std::end(title_blocks)) {
                parent.fields.claim(name, at);
                grid_.emplace(rows_, vocabulary, units_, page_titles_[static_cast<std::size_t>(title - title_blocks)], XmlGridInput::Kind::schematic_title);
            }
        } else if (parent.tag == Tag::tables && name == "Table") {
            grid_.emplace(rows_, vocabulary, units_, rows_.child(design_->schematic, "Tables").value(), XmlGridInput::Kind::schematic_table);
        }
        if (grid_) return grid_->start(name, attributes, at);

        const auto match = std::ranges::find_if(children, [&](const Child& rule) {
            return rule.parent == parent.tag && rule.name == name;
        });
        auto tag = Tag::scalar;
        if (match != std::end(children)) {
            tag = match->tag;
            if (parent.tag == Tag::route_owner && ((tag == Tag::net_members && parent.name != "Net") ||
                    (tag == Tag::bus_members && parent.name != "Bus")))
                throw xml::Error(at, "unexpected membership collection for schematic XML route owner");
            if (!match->repeated) parent.fields.claim(name, at);
        } else if (parent.tag == Tag::simulator) {
            if (std::ranges::find(simulation_layout::arguments, name, &simulation_layout::ArgumentGroup::type)
                    != simulation_layout::arguments.end()) tag = Tag::argument_group;
            if (std::ranges::find(simulation_layout::options, name, &simulation_layout::OptionGroup::name)
                    != simulation_layout::options.end()) tag = Tag::option_group;
            if (tag != Tag::scalar) parent.fields.claim(name, at);
        }
        if (tag == Tag::sheet) start_sheet();
        if (tag == Tag::library_resource) { resource_depth_ = 1; return; }
        if (tag == Tag::components_library)
            library_.emplace(input_, rows_, rows_.child(design_->schematic, "CacheLib").value(), units_.unit(), diagnostics_,
                current_defaults_);
        if (tag == Tag::cached_component) library_->open_component();
        if (tag == Tag::placed_part) placement_->open(at);
        if (tag == Tag::placed_classification) placed_classification_ = {};
        if (tag == Tag::route_owner) topology_->open_owner(parent.tag == Tag::buses);
        if (tag == Tag::wire) topology_->open_wire();
        if (tag == Tag::drawing) drawings_->open();
        if (tag == Tag::simulator) {
            const auto initial = default_schematic_simulator();
            simulator_ = rows_.append("Simulator", design_->schematic, "ssimulator", initial.values);
            (void)rows_.append("Signals", *simulator_, "signals");
        }
        stack_.push_back({tag, std::string(name), XMLFields(attributes, vocabulary, name, at), at});
    }

    void end(std::string_view name, xml::Position at) override {
        if (resource_depth_) { --resource_depth_; return; }
        if (auto* pattern = current_pattern()) {
            pattern->end(name, at);
            if (pattern->complete()) library_->finish_pattern(at);
            return;
        }
        if (auto* symbol = current_symbol()) {
            symbol->end(name, at);
            if (symbol->complete()) library_->finish_symbol();
            return;
        }
        if (grid_) {
            grid_->end();
            if (grid_->done()) {
                if (const auto& location = grid_->table_location()) table_locations_.push_back(*location);
                grid_.reset();
            }
            return;
        }
        auto row = std::move(stack_.back());
        stack_.pop_back();
        auto& fields = row.fields;
        switch (row.tag) {
        case Tag::scalar: {
            auto& parent = stack_.back();
            const auto role = xml_content_role(vocabulary, parent.name, row.name);
            parent.fields.insert(std::move(row.name), std::move(row.text), role, row.position);
            break;
        }
        case Tag::argument: simulator_items_.push_back(unicode::from_utf8(row.text)); break;
        case Tag::source: finish_source(row); break;
        case Tag::components_library:
            row.require("Library");
            library_header(row, u"DipTrace-ComponentLibrary");
            library_->finish();
            break;
        case Tag::library_folder: library_->folder(unicode::from_utf8(row.text)); break;
        case Tag::cached_component: library_->finish_component(fields, row.position); break;
        case Tag::patterns_library: library_header(row, u"DipTrace-PatternLibrary"); break;
        case Tag::schematic: finish_design(row); break;
        case Tag::placed_part: placement_->close(fields); break;
        case Tag::placed_path: placement_->path(fields); break;
        case Tag::placed_marking: placement_->marking(row.name, fields); break;
        case Tag::placed_user: placement_->user_field(fields); break;
        case Tag::placed_pin: placement_->pin_override(fields); break;
        case Tag::placed_category: placement_->category(fields); break;
        case Tag::placed_classification:
            row.require("Type");
            placement_->classification(std::move(placed_classification_));
            break;
        case Tag::placed_type:
            placed_classification_.name = unicode::from_utf8(row.text);
            placed_classification_.key = fields.integer("Index", -1);
            break;
        case Tag::placed_subtype:
            placed_classification_.subtype = unicode::from_utf8(row.text);
            placed_classification_.subkey = fields.integer("Index", -1);
            break;
        case Tag::sheets_settings: sheet_settings(row); break;
        case Tag::sheet: sheet(row); break;
        case Tag::border: border(fields); break;
        case Tag::settings: settings(row); break;
        case Tag::markings: markings(row); break;
        case Tag::label: label(row); break;
        case Tag::user_label: user_label(fields); break;
        case Tag::grid: grid(fields); break;
        case Tag::origin: origin(fields); break;
        case Tag::widths: widths(fields); break;
        case Tag::bus_connections: bus_connections(row); break;
        case Tag::pin_numbers: pin_numbers(fields); break;
        case Tag::net_name: update_settings({{"NetNameFontSize", font_size(fields, 4.)}}); break;
        case Tag::erc: erc(fields); break;
        case Tag::net_class: net_class(row); break;
        case Tag::group: group(row); break;
        case Tag::route_owner: topology_->close_owner(fields, row.position); break;
        case Tag::wire: topology_->close_wire(fields, row.position); break;
        case Tag::vertex: topology_->vertex(fields); break;
        case Tag::net_member: topology_->net_member(fields, row.position); break;
        case Tag::bus_member: topology_->bus_member(fields, row.position); break;
        case Tag::connector: topology_->connector(fields, row.position); break;
        case Tag::pair: topology_->pair(fields, row.position); break;
        case Tag::drawing: drawings_->close(fields, row.position); break;
        case Tag::drawing_point: drawings_->point(fields); break;
        case Tag::drawing_line: drawings_->text_line(row.text); break;
        case Tag::picture_path: drawings_->picture_path(fields); break;
        case Tag::project:
            initialize_project_library_settings(rows_, design_->schematic, "Schematic", fields.boolean("Sorted", false));
            break;
        case Tag::folder: project_path(fields, true); break;
        case Tag::library: project_path(fields, false); break;
        case Tag::cache_count: cache_count_ = fields.integer("Count", 0); break;
        case Tag::simulator: finish_simulator(row); break;
        case Tag::signal: signal(fields); break;
        case Tag::argument_group: simulation_arguments(row); break;
        case Tag::option_group: simulation_options(row); break;
        case Tag::sheets: case Tag::user_labels: case Tag::net_classes:
        case Tag::folders: case Tag::libraries: case Tag::tables: case Tag::groups:
        case Tag::nets: case Tag::buses: case Tag::connectors: case Tag::pairs: case Tag::wires:
        case Tag::vertices: case Tag::bus_members: case Tag::net_members: case Tag::signals:
        case Tag::drawings: case Tag::drawing_points: case Tag::drawing_lines:
        case Tag::placed_components: case Tag::placed_pins: case Tag::placed_users: case Tag::placed_classifications:
        case Tag::library_resource: case Tag::library_patterns: case Tag::library_folders: case Tag::cached_components: break;
        }
        fields.finish();
    }

    void text(std::string_view value, xml::Position at) override {
        if (resource_depth_) return;
        if (auto* pattern = current_pattern()) return pattern->text(value, at);
        if (auto* symbol = current_symbol()) return symbol->text(value, at);
        if (grid_) return grid_->text(value, at);
        if (stack_.empty()) return;
        auto& current = stack_.back();
        if (current.tag == Tag::scalar || current.tag == Tag::argument || current.tag == Tag::drawing_line
                || current.tag == Tag::library_folder || current.tag == Tag::placed_type || current.tag == Tag::placed_subtype)
            current.text += value;
        else if (value.find_first_not_of(" \t\r\n") != value.npos)
            throw xml::Error(at, "unexpected text in XML " + current.name);
    }

    [[nodiscard]] XmlFootprintInput* current_pattern() const {
        return library_ ? library_->current_pattern() : nullptr;
    }
    [[nodiscard]] XmlCachedSymbol* current_symbol() {
        return library_ ? library_->current_symbol() : nullptr;
    }

    void start_document(XMLFields& fields) {
        if (fields.text("Type", u"") != u"DipTrace-Schematic")
            throw UnsupportedFileError("not a schematic XML document", {}, "dchxml");
        const auto declaration = unicode::to_utf8(fields.text("Version", u""));
        const auto application = xml_application(declaration, schematic_xml_input_families,
            schematic_xml_default_input, "schematic", "dchxml");
        units_ = LengthScale(length_unit(unicode::to_utf8(fields.text("Units", u"mm"))));
        const auto root = rows_.append("SchematicDocument");
        const auto design = rows_.append("Schematic", root, "Schematic");
        design_.emplace(Design{root, design, rows_.append("Settings", design, "Settings", {
            {"UnitsMM", units_.unit() == LengthUnit::mm}, {"UnitsMIL", units_.unit() == LengthUnit::mil},
            {"UnitsINCH", units_.unit() == LengthUnit::inch}}),
            rows_.append("Pages", design, "Pages"), rows_.append("NetClasses", design, "NetClasses"),
            rows_.append("GlobalUserFields", design, "ShowUserfield_Global"),
            rows_.append("ProjectFolders", design, "ProjectLibs_Folders"),
            rows_.append("ProjectLibraries", design, "ProjectLibs_Libs")});
        static const auto defaults = default_schematic_document();
        for (const auto& child : defaults.children.front().record.children)
            if (child.name != "ssimulator" && !rows_.child(design, child.name))
                (void)rows_.append_tree(child.record, design, child.name);
        topology_.emplace(rows_, units_, design, sheet_keys_, group_keys_, class_keys_);
        drawings_.emplace(rows_, units_, rows_.child(design, "Shapes").value(), *topology_);
        current_defaults_ = application.compare({5, 3, 5, 1}) >= 0;
        placement_.emplace(rows_, units_, rows_.child(design, "Components").value(), current_defaults_);
    }

    void finish_source(const Frame& row) {
        row.require("Schematic");
        bind_cache_prefix(row.position);
        const auto count = static_cast<std::size_t>(cache_count_);
        placement_->bind(library_ ? &*library_ : nullptr, sheet_keys_, group_keys_, pages_, count);
        if (library_) library_->finish_cache(count);
        topology_->bind(*placement_, diagnostics_);
        bind_simulation_ground(rows_, *simulator_, ground_key_, topology_->net(ground_key_));
        for (const auto& signal : signals_)
            bind_simulation_signal(rows_, signal.row, signal.kind, signal.key,
                signal.kind == 1 ? topology_->net(signal.key) : placement_->part(signal.key));
        drawings_->report(diagnostics_);
    }

    void bind_cache_prefix(xml::Position at) {
        const auto schematic = design_->schematic;
        const auto cache = rows_.child(schematic, "CacheLib").value();
        const auto slots = rows_.children(rows_.child(cache, "Slots").value(), "Slot");
        if (cache_count_ < 0 || static_cast<std::uint64_t>(cache_count_) > slots.size())
            throw xml::Error(at, "XML design-cache count exceeds its component definition prefix");
        update_design({{"DesignCache_Count", cache_count_ - 1}});
        const auto links = rows_.child(schematic, "DesignCache_Links").value();
        for (std::int64_t i = 0; i != cache_count_; ++i) {
            const auto link = rows_.append("DesignCacheLink", links, "Link", {{"Slot", i}});
            rows_.resolve(link, "Slot", slots[static_cast<std::size_t>(i)]);
        }
    }

    void library_header(Frame& row, std::u16string_view expected) const {
        if (row.fields.text("Type", expected) != expected) throw xml::Error(row.position, "unexpected embedded library type");
        (void)row.fields.text("Version", u"");
        if (const auto name = row.fields.take("Units")) (void)length_unit(unicode::to_utf8(name->text()));
    }

    void finish_design(const Frame& row) {
        row.require("SheetSettings");
        row.require("Settings");
        for (const auto& location : table_locations_) bind_table_location(location);
        if (class_keys_.empty())
            class_keys_.emplace(0, rows_.append("NetClass", design_->net_classes, "NetClass", schematic_class_rule_defaults));
        if (!simulator_)
            simulator_ = rows_.append_tree(default_schematic_simulator(), design_->schematic, "ssimulator");
    }

    void bind_table_location(const XmlGridInput::TableLocation& location) {
        const auto sheet = sheet_keys_.find(location.sheet);
        if (sheet == sheet_keys_.end()) throw xml::Error(location.at, "unresolved XML table sheet Id");
        rows_.resolve(location.table, "Sheet", sheet->second);
        if (location.group < 0) return;
        const auto group = group_keys_.find(location.group);
        if (group == group_keys_.end()) throw xml::Error(location.at, "unresolved XML table group Id");
        rows_.resolve(location.table, "GroupRef", group->second);
    }

    void update_settings(std::initializer_list<NamedValue> values) { rows_.update("Settings", design_->settings, values); }
    void update_design(std::initializer_list<NamedValue> values) { rows_.update("Schematic", design_->schematic, values); }

    double length(XMLFields& fields, std::string_view name, double fallback = 0.) const {
        return units_.to_shared(fields.number(name, fallback));
    }

    double stroke(XMLFields& fields, std::string_view name) const {
        const auto width = fields.number(name, -1.);
        return width < 0. ? width : units_.to_shared(width);
    }

    void sheet_settings(Frame& row) {
        auto& fields = row.fields;
        row.require("Sheets");
        update_settings({{"DisplayTitles", fields.boolean("DisplayTitles", false)}, {"DisplaySheet", fields.boolean("DisplaySheet", true)}});
        const auto active = fields.integer("ActiveSheet", 0);
        if (active < 0 || static_cast<std::uint64_t>(active) >= pages_.size())
            throw xml::Error(row.position, "XML active sheet must identify a current sheet position");
        const auto page = pages_[static_cast<std::size_t>(active)];
        rows_.resolve(design_->schematic, "ActivePage", page);
        rows_.update("SchematicDocument", design_->root, {{"Scale", rows_.number("Page", page, "PageScale") * 100.},
            {"Xpos", rows_.number("Page", page, "PageXPos")}, {"Ypos", rows_.number("Page", page, "PageyPos")}});
    }

    void start_sheet() {
        page_ = rows_.append("Page", design_->pages, "Page");
        static const auto defaults = default_schematic_page();
        for (const auto& child : defaults.children) (void)rows_.append_tree(child.record, *page_, child.name);
        page_titles_ = rows_.children(rows_.child(*page_, "TitleBlocks").value(), "TitleBlock");
        if (page_titles_.size() != std::size(title_blocks)) throw std::logic_error("incomplete schematic title placement catalogue");
    }

    void sheet(Frame& row) {
        auto& fields = row.fields;
        const auto key = fields.integer("Id", static_cast<std::int64_t>(pages_.size()));
        if (!sheet_keys_.emplace(key, *page_).second) throw xml::Error(row.position, "duplicate XML sheet Id");
        constexpr std::string_view types[]{"Normal", "Hierarchy Block"};
        const auto position = units_.from_xml({fields.number("XPos", 0.), fields.number("YPos", 0.)});
        rows_.update("Page", *page_, {{"Name", fields.text("Name", u"")}, {"PageType", choice(fields, "Type", types)},
            {"PageHiddenId", fields.integer("BlockId", 0)}, {"PageScale", fields.number("Scale", 1.)},
            {"PageXPos", position.x}, {"PageyPos", position.y}, {"PageWidth", length(fields, "SheetWidth")},
            {"PageHeight", length(fields, "SheetHeight")}, {"FLeft", length(fields, "LeftMargin")},
            {"FTop", length(fields, "TopMargin")}, {"FRight", length(fields, "RightMargin")},
            {"FBottom", length(fields, "BottomMargin")}});
        pages_.push_back(*page_);
        page_.reset();
    }

    void border(XMLFields& fields) {
        rows_.update("Page", *page_, {{"Zones", fields.boolean("Visible", false)}, {"ZoneBorder", fields.boolean("Border", false)},
            {"HorzZones", fields.integer("HorzZones", 0)}, {"VertZones", fields.integer("VertZones", 0)},
            {"ZoneStandard", fields.integer("Standard", 0)}, {"ZoneFontName", fields.text("FontName", u"")},
            {"ZoneFontSize", font_size(fields, 0.)}, {"FontLineWidth", stroke(fields, "FontLineWidth")},
            {"HorzZoneBorder", length(fields, "HorzBorderSize")}, {"VertZoneBorder", length(fields, "VertBorderSize")}});
    }

    void settings(Frame& row) {
        for (const auto section : {"Markings", "Grid", "Origin", "LineWidth", "BusConnections", "PinNumbers"}) row.require(section);
        update_design({{"HidePower", row.fields.boolean("HidePower", false)}, {"ProjectDir", row.fields.text("ProjectDir", u"")}});
    }

    void markings(Frame& row) {
        for (const auto item : {"RefDesGlobal", "NameGlobal", "ValueGlobal", "ManufacturerGlobal", "DatasheetGlobal"}) row.require(item);
        auto& fields = row.fields;
        update_design({{"PartFontVector", fields.boolean("FontVector", true)}, {"PartFontWidth", stroke(fields, "FontWidth")},
            {"PartFontScale", fields.number("FontScale", 1.)}});
        if (fields.has("FontName")) update_settings({{"MarkingFontName", fields.text("FontName", u"")}});
        update_settings({{"PartFontSize", font_size(fields)},
            {"PartFontMono", fields.boolean("FontMono", false)}, {"UsePartFontColor", fields.boolean("UsePartFontColor", true)},
            {"PartFontColor", fields.integer("FontColor", 0)}});
    }

    void label(Frame& row) {
        auto& fields = row.fields;
        Tuple values{choice(fields, "Show", label_names)};
        if (row.name == "RefDesGlobal" || row.name == "NameGlobal") values.push_back(choice(fields, "ShowPart", label_names));
        values.push_back(choice(fields, "Align", alignments));
        update_design({{"Show" + row.name.substr(0, row.name.size() - 6) + "_Global", std::move(values)}});
    }

    void user_label(XMLFields& fields) {
        (void)rows_.append("GlobalUserField", design_->user_labels, "pt", {{"Name", fields.text("Name", u"")},
            {"Value", fields.text("Value", u"")}, {"Show", choice(fields, "Show", label_names)},
            {"Align", choice(fields, "Align", alignments)}});
    }

    void grid(XMLFields& fields) {
        update_settings({{"GridEnabled", fields.boolean("Visible", true)}, {"GridSnap", fields.boolean("Snap", true)},
            {"GridSize", units_.to_shared(fields.required("Size").number())}});
    }

    void origin(XMLFields& fields) {
        const auto point = units_.from_xml({fields.number("X", 0.), fields.number("Y", 0.)});
        update_design({{"OriginX", point.x}, {"OriginY", point.y}});
        update_settings({{"OriginEnabled", fields.boolean("Visible", false)}, {"clAxis", fields.integer("AxisColor", 0)}});
    }

    void widths(XMLFields& fields) {
        const auto width = [&](std::string_view name) { return units_.to_shared(fields.required(name).number()); };
        update_settings({{"WireLineWidth", width("Wire")}, {"NodeSize", width("NodeSize")}, {"BusLineWidth", width("Bus")},
            {"TableLineWidth", width("Table")}, {"TitlesLineWidth", width("Titles")}});
    }

    void bus_connections(Frame& row) {
        constexpr std::string_view modes[]{"NetName", "Number"}, positions[]{"Above", "Below"};
        auto& fields = row.fields;
        const auto mode = fields.required("Show").choice(modes), position = fields.required("Position").choice(positions);
        if ((mode != 0 && mode != 1) || (position != 0 && position != 1))
            throw xml::Error(row.position, "invalid bus connection label choice");
        update_settings({{"BusConNetName", mode == 0}, {"BusConNetNumber", mode == 1},
            {"BusConAbove", position == 0}, {"BusConBelow", position == 1}, {"BusConnectionFont", font_size(fields)}});
    }

    void pin_numbers(XMLFields& fields) {
        const auto visible = fields.boolean("Visible", true);
        update_settings({{"ShowPinNumbers", visible}, {"HidePinNumbers", !visible}, {"PinNumberFont", font_size(fields, 6., "Font")}});
    }

    void erc(XMLFields& fields) {
        update_settings({{"ERC_PinType", fields.boolean("CheckPinType", true)},
            {"ERC_NotConnected", fields.boolean("CheckNotConnected", true)}, {"ERC_SinglePin", fields.boolean("CheckSinglePin", true)},
            {"ERC_Short", fields.boolean("CheckShort", true)}, {"ERC_PinSuperimpose", fields.boolean("CheckPinSuperimpose", true)},
            {"ERC_VCCTemplate", fields.text("VCCTemplate", u"")}, {"ERC_GNDTemplate", fields.text("GNDTemplate", u"")}});
    }

    void net_class(Frame& row) {
        auto& fields = row.fields;
        const auto key = fields.integer("Id", static_cast<std::int64_t>(class_keys_.size()));
        if (class_keys_.contains(key)) throw xml::Error(row.position, "duplicate XML net-class Id");
        constexpr std::string_view types[]{"Normal", "Differential Pair"};
        const auto optional_length = [&](std::string_view name) { return fields.has(name) ? length(fields, name) : -1.; };
        const auto node = rows_.append("NetClass", design_->net_classes, "NetClass", {
            {"Name", fields.text("Name", u"")}, {"Type", choice(fields, "Type", types)}, {"UpdateId", fields.integer("UpdateId", 0)},
            {"Width", optional_length("Width")}, {"Clearance", optional_length("Clearance")}});
        auto rules = schematic_class_rule_defaults;
        for (auto& rule : rules)
            if (const auto saved = fields.take(rule.name)) rule.value = units_.to_shared(saved->number());
        rows_.update("NetClass", node, rules);
        class_keys_.emplace(key, node);
    }

    void group(Frame& row) {
        auto& fields = row.fields;
        const auto key = fields.integer("Id", static_cast<std::int64_t>(group_keys_.size()));
        if (group_keys_.contains(key)) throw xml::Error(row.position, "duplicate XML group Id");
        const auto node = rows_.append("SchematicGroup", rows_.child(design_->schematic, "Groups").value(), "Group", {
            {"X", 0.}, {"Y", 0.}, {"Enabled", fields.boolean("Enabled", true)}, {"Selected", fields.boolean("Selected", false)}});
        group_keys_.emplace(key, node);
    }

    void project_path(XMLFields& fields, bool folder) {
        const auto path = fields.text("Path", u"");
        (void)rows_.append("LibraryPath", folder ? design_->folders : design_->libraries, folder ? "Folder" : "Lib", {
            {"Path", path}, {"VariablePath", fields.text("Var", path)}});
    }

    void finish_simulator(Frame& row) {
        auto& fields = row.fields;
        constexpr std::string_view kinds[]{"None", "Small-Signal AC", "DC Transfer Function", "None", "Noise",
            "None", "None", "None", "None", "Transient", "Digital"};
        rows_.update("Simulator", *simulator_, {{"tp", choice(fields, "Type", kinds)}, {"gndname", fields.text("GndNetName", u"")}});
        ground_key_ = fields.integer("GndNetId", -1);
        static const auto defaults = default_schematic_simulator();
        for (const auto& child : defaults.children)
            if (!rows_.child(*simulator_, child.name) && (child.name == "signals" || child.name == "sim_digital" || child.name.starts_with("Options")))
                (void)rows_.append_tree(child.record, *simulator_, child.name);
    }

    void signal(XMLFields& fields) {
        constexpr std::string_view kinds[]{"Current", "Voltage"};
        const auto kind = fields.required("Type").choice(kinds);
        const auto key = fields.required("Id").integer();
        const auto row = rows_.append("SimulationSignal", rows_.child(*simulator_, "signals").value(), "signal", {
            {"signal_display_name", fields.text("DisplayName", u"")}, {"signal_plotted", fields.boolean("Plotted", false)},
            {"signal_visible", fields.boolean("Visible", false)}, {"signal_color", fields.integer("Color", 0)}});
        signals_.push_back({row, kind, key});
    }

    void simulation_arguments(Frame& row) {
        const auto group = std::ranges::find(simulation_layout::arguments, row.name, &simulation_layout::ArgumentGroup::type);
        std::vector<NamedValue> fields;
        auto item = simulator_items_.begin();
        bool missing = false;
        for (const auto name : group->fields) {
            if (const auto value = row.fields.take(name)) {
                if (missing) throw xml::Error(row.position, "incomplete named simulator argument sequence");
                fields.push_back({std::string(name), value->text()});
            } else missing = true;
        }
        for (auto i = fields.size(); i != group->fields.size() && item != simulator_items_.end(); ++i, ++item)
            fields.push_back({std::string(group->fields[i]), std::move(*item)});
        const auto node = rows_.append(group->type, *simulator_, group->name, fields);
        for (; item != simulator_items_.end(); ++item) (void)rows_.append("SimulationItem", node, "Item", {{"Value", std::move(*item)}});
        simulator_items_.clear();
    }

    void simulation_options(Frame& row) {
        static const auto defaults = default_schematic_simulator();
        const auto group = std::ranges::find(simulation_layout::options, row.name, &simulation_layout::OptionGroup::name);
        const auto initial = std::ranges::find(defaults.children, row.name, &ChildInit::name);
        std::vector<NamedValue> fields = initial->record.values;
        for (const auto& field : group->fields) {
            const auto value = row.fields.take(field.name);
            if (!value) continue;
            auto target = std::ranges::find(fields, field.name, &NamedValue::name);
            switch (field.kind) {
            case FieldKind::text: target->value = value->text(); break;
            case FieldKind::integer: target->value = value->integer(); break;
            case FieldKind::boolean: target->value = value->boolean(); break;
            default: throw std::logic_error("unsupported simulator option type");
            }
        }
        (void)rows_.append(row.name, *simulator_, row.name, fields);
    }
};

} // namespace
} // namespace diptrace::detail

namespace diptrace::schematic {

std::span<const std::array<int, 2>> xml_read_families() noexcept { return detail::schematic_xml_input_families; }

Document read_dchxml(detail::XmlSource input, const XmlInputContext& context) {
    const auto& diagnostics = context.diagnostics;
    try {
        return detail::Decoder(diagnostics).decode(input);
    } catch (const std::exception& error) {
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "dchxml", error.what(), {},
            {}, Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

Document read_dchxml(std::span<const std::uint8_t> input, const XmlInputContext& context) {
    return read_dchxml(detail::XmlSource(input), context);
}

Document read_dchxml(std::string_view input, const XmlInputContext& context) {
    return read_dchxml(std::span{reinterpret_cast<const std::uint8_t*>(input.data()), input.size()}, context);
}

} // namespace diptrace::schematic
