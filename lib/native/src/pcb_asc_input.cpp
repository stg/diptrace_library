#include "binary_grid_input.hpp"
#include "pcb_asc_cache.hpp"
#include "pcb_asc_graphics.hpp"
#include "pcb_asc_placement.hpp"
#include "pcb_asc_routes.hpp"
#include "pcb_asc_settings.hpp"
#include "pcb_asc_values.hpp"

#include "pcb_dip_wire.hpp"
#include "pcb_import.hpp"
#include "pcb_import_checks.hpp"
#include "pcb_import_connections.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"

#include <diptrace/pcb.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace diptrace::detail {
namespace {
#include "generated/pcb_asc_revisions.inc"

using namespace pcb_asc;
namespace settings = pcb_asc_settings;

class Input {
public:
    explicit Input(const Diagnostics& diagnostics) : diagnostics_(diagnostics) {}
    Document decode(Reader source);

private:
    Value current(Node, std::string_view type, std::string_view field);
    Value scalar(Reader, std::string_view type, std::string_view field);
    void mapped(Fields&, std::string_view type, std::span<const settings::FieldName>, Values&);
    void panel(Node, Fields&);
    void markings(Node, std::optional<Reader>);
    void variants(Node, std::optional<Reader>);
    void document_settings(Node, Fields&);
    void design_rules(Node, Fields&);
    void outline(Node, std::optional<Reader>);
    void copper(Node, std::optional<Reader>);
    void non_signals(Node, std::optional<Reader>);
    void visibility(Fields&);
    void via_styles(Node, std::optional<Reader>);
    void stack(Node, std::optional<Reader>);
    void groups(Node, std::optional<Reader>);
    void hierarchy(Node, std::optional<Reader>);
    void classes(Node, std::optional<Reader>);
    void class_properties(Node, Reader, bool uniform, bool differential);
    void class_details(std::optional<Node>, Reader);
    void matrix(Node, std::optional<Reader>);
    GraphicKeys nets(Node, std::optional<Reader>, PlacedPads&, std::optional<Reader> pairs, std::optional<Reader> archived,
        SavedRouteTargets*, bool keep_teardrops);
    void length_rules(Node, std::optional<Reader> main, std::optional<Reader> rules, PlacedPads&, const GraphicKeys&,
        std::vector<PcbImportLengthScope>* check_scopes);
    void design_checks(Node, Reader, const PcbCheckLookup&);
    void dimensions(Node, std::optional<Reader>, const PcbDimensionLookup&);
    void tables(Node, std::optional<Reader>, const PlacedPads&);
    void table_grid(Node, Fields&, std::size_t where);
    void table_update(Node, Fields&, std::size_t& unresolved);
    void table_rows(Node, std::optional<Reader>, std::span<const Node>, std::size_t& unresolved);
    std::optional<Node> custom_layer(std::int64_t) const;
    void bind_document_graphic(Node, std::string_view type, std::int64_t layer, std::int64_t group,
        std::optional<Reader> custom, std::int64_t custom_family, std::int64_t fallback, std::size_t where);
    void document_graphic_notices() const;
    void named(Fields, std::string_view type, Values&);

    LibraryImport rows_{pcb::schema(), pcb_import_prototype};
    struct Plane { Node layer; std::int64_t key; std::size_t position; };
    std::vector<Plane> planes_;
    std::vector<Node> layers_, custom_, vias_, classes_, variants_;
    std::vector<std::int64_t> custom_keys_;
    bool custom_keys_positional_ = true;
    std::size_t normalized_document_layers_ = 0, unavailable_document_layers_ = 0;
    std::unordered_map<std::int64_t, Node> groups_;
    PcbHierarchyBlocks blocks_;
    const Diagnostics& diagnostics_;
    std::optional<double> routing_width_, routing_clearance_;
    std::vector<PcbNetRoutingCopy> net_routing_copies_;
};

Document Input::decode(Reader source) {
    auto fields = index_fields(source);
    source.finish();
    auto header = require(fields, u"Source", 0);
    if (header.text() != u"DipTrace-PCBN")
        throw UnsupportedFileError("not a PCB ASC document", {}, "asc");
    const auto revision = header.strict_integer();
    header.end();
    if (!std::ranges::binary_search(pcb_asc_input_versions, revision)) {
        const FormatVersion value = std::in_range<int>(revision) ? FormatVersion{static_cast<int>(revision)} : FormatVersion{std::to_string(revision)};
        throw UnsupportedFileError("unsupported PCB ASC revision", "pcb", "asc", value, "version");
    }
    auto unit = require(fields, u"Units", 0);
    const auto display = unit_name(length_unit(unicode::to_utf8(unit.text())));
    unit.end();
    Values root{{"Units", unicode::from_utf8(display)}};
    // These are view coordinates in common units; the display choice does not
    // convert them or the authored board geometry.
    if (const auto scale = take(fields, u"Scale"))
        root.push_back({"Scale", read_field(*scale, [](Reader& value) { return value.number().value; })});
    for (const auto axis : {u"Xpos", u"Ypos"})
        if (const auto value = take(fields, axis)) root.push_back({unicode::to_utf8(axis), read_field(*value, length)});
    auto board_input = require(fields, u"Board", 0);
    reject_remaining(fields);
    const auto document = rows_.append("PcbDocument", {}, {}, root);
    auto board_fields = index_fields(board_input);
    board_input.end();
    Values values;
    for (const auto group : settings::board) mapped(board_fields, "Board", group, values);
    mapped(board_fields, "Board", settings::project_library_header, values);
    mapped(board_fields, "Board", settings::project_library_sort, values);
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides) {
        const auto prefix = pcb_marking_prefix(label, "_Global_", side);
        for (const auto suffix : {"Show", "Align"}) {
            auto name = prefix + suffix;
            if (const auto field = take(board_fields, unicode::from_utf8(name)))
                values.push_back({std::move(name), read_field(*field, &Reader::strict_integer)});
        }
    }
    for (const auto extent : {u"Xmin", u"Ymin", u"Xmax", u"Ymax"})
        if (const auto field = take(board_fields, extent)) (void)read_field(*field, length);
    const auto board = rows_.append("Board", document, "Board", values);
    panel(board, board_fields);
    markings(board, take(board_fields, u"Userfields_Global"));
    variants(board, take(board_fields, u"AssemblyVariants"));
    outline(board, take(board_fields, u"Points"));
    copper(board, take(board_fields, u"Layers"));
    non_signals(board, take(board_fields, u"NonSignals"));
    visibility(board_fields);
    via_styles(board, take(board_fields, u"ViaStyles"));
    stack(board, take(board_fields, u"LayerStack"));
    groups(board, take(board_fields, u"Groups"));
    hierarchy(board, take(board_fields, u"Hierarchy_Sheets"));
    document_settings(board, board_fields);
    classes(board, take(board_fields, u"NetClasses"));
    matrix(board, take(board_fields, u"CTC_Cells"));
    const auto board_dimensions = take(board_fields, u"Dimensions");
    const bool has_dimensions = board_dimensions && board_dimensions->next_kind() == Kind::open;
    const auto checks = take(board_fields, u"DesignErrors");
    const bool has_checks = checks && checks->next_kind() == Kind::open;
    auto pads = PlacementInput(rows_, layers_, vias_, variants_, groups_, blocks_, diagnostics_)
        .read(board, take(board_fields, u"Components"), has_dimensions || has_checks);
    auto pairs = take(board_fields, u"DifferentialPairs");
    auto archived_pairs = take(board_fields, u"RemovedDifferentialPairs");
    SavedRouteTargets routes;
    const auto net_keys = nets(board, take(board_fields, u"Nets"), pads, pairs, archived_pairs,
        has_dimensions || has_checks ? &routes : nullptr, has_checks);
    read_ratlines(rows_, board, pads, take(board_fields, u"Connections"), diagnostics_);
    const auto main_length = take(board_fields, u"MainLengthRule"), lengths = take(board_fields, u"LengthRules");
    std::vector<PcbImportLengthScope> length_scopes;
    length_rules(board, main_length, lengths, pads, net_keys, has_checks ? &length_scopes : nullptr);
    const GraphicReferences graphics{layers_, custom_, groups_, net_keys};
    const auto drawings = read_board_drawings(rows_, board, take(board_fields, u"Shapes"), graphics, diagnostics_);
    const auto pours = read_board_pours(rows_, board, take(board_fields, u"CopperPours"), graphics, diagnostics_);
    if (board_dimensions) dimensions(board, board_dimensions,
        [&](PcbDimensionTarget mode, std::int64_t number, std::int64_t member) -> std::optional<Node> {
            using enum PcbDimensionTarget;
            switch (mode) {
            case pad: case footprint_drawing: case hole: case component:
                return pads.dimension_target(mode, number, member);
            case trace: return find_saved_route(routes.traces, {number, member});
            case drawing: case pour: {
                const auto& scope = mode == drawing ? drawings : pours;
                const auto saved = scope.find(number);
                return saved != scope.end() ? std::optional{saved->second} : std::nullopt;
            }
            default: return {};
            }
        });
    tables(board, take(board_fields, u"Tables"), pads);
    if (checks) {
        const auto named = [](const GraphicKeys& index, std::int64_t key) -> std::optional<Node> {
            const auto saved = index.find(key);
            return saved != index.end() ? std::optional{saved->second} : std::nullopt;
        };
        design_checks(board, *checks, [&](PcbCheckDomain domain, const PcbCheckTarget& saved) {
            using enum PcbCheckDomain;
            PcbCheckSelection result;
            switch (domain) {
            case pad:
                if (const auto* target = pads.find(saved.object, saved.member)) result.target = target->pad;
                break;
            case hole: result.target = pads.saved_check_hole(saved.object, saved.member); break;
            case trace:
                if (const auto owner = find_saved_route(routes.traces, {saved.object, saved.member})) {
                    result.target = saved.point < 0 ? owner : pcb_owned_row(rows_, *owner, "Points", "Point", saved.point);
                    if (!result.target) result.use_scope(*owner, "PcbTrace");
                } else if (const auto net = named(net_keys, saved.object)) result.use_scope(*net, "PcbNet");
                break;
            case drawing:
                if (saved.extended < 0) result.target = named(drawings, saved.object);
                else if (const auto* component = pcb_saved_at(pads.placements, saved.extended)) result.target = component->component;
                break;
            case pour: result.target = named(pours, saved.object); break;
            case outline:
                result.target = saved.point < 0 ? std::optional{board} : pcb_owned_row(rows_, board, "Points", "pt", saved.point);
                break;
            case teardrop:
                if (const auto net = named(net_keys, saved.object)) {
                    result.known_teardrop_scope = rows_.child(*net, "Teardrops").has_value();
                    result.target = find_saved_route(routes.teardrops, {saved.object, saved.member});
                }
                break;
            case center:
                if (const auto pair = pcb_owned_row(rows_, board, "DifferentialPairs", "DifferentialPair", saved.object)) {
                    if (const auto segment = pcb_owned_row(rows_, *pair, "Segments", "Segment", saved.member)) {
                        result.target = pcb_owned_row(rows_, *segment, "CenterPoints", "CenterPoint", saved.point);
                        if (!result.target) result.use_scope(*segment, "PcbPairSegment");
                    } else result.use_scope(*pair, "PcbDifferentialPair");
                }
                break;
            case length:
                if (const auto* rule = pcb_saved_at(length_scopes, saved.object); rule && rule->owner) {
                    if (const auto* connection = pcb_saved_at(rule->connections, saved.member)) result.target = *connection;
                    if (!result.target) result.use_scope(*rule->owner, "PcbLengthRule");
                }
                break;
            default: break;
            }
            return result;
        });
    }
    document_graphic_notices();
    read_cache_directory(rows_, board, board_fields, diagnostics_);
    if (const auto pictures = take(board_fields, u"PictureCount"))
        if (read_field(*pictures, &Reader::strict_integer) < 0)
            throw asc::Error(pictures->position(), "negative PCB ASC picture count");
    reject_remaining(board_fields);
    auto automatic_refdes = complete_pcb_markings(rows_, board, "asc", diagnostics_);
    for (auto& target : automatic_refdes) target.printed_center = pads.placements.at(target.component).printed_center;
    auto model = rows_.finish();
    rebuild_pcb_automatic_refdes(model, automatic_refdes, diagnostics_);
    if (!net_routing_copies_.empty()) {
        const auto nets = model.root().child("Board").child("Nets").children("Net");
        for (std::size_t i = 0; i < nets.size(); ++i)
            report_pcb_net_routing_copy(diagnostics_, "asc", nets[i], net_routing_copies_.at(i));
    }
    return model;
}

Value Input::current(Node node, std::string_view type, std::string_view name) {
    if (rows_.assembler().has(node, rows_.field(type, name))) return rows_.get(type, node, name);
    return rows_.definition(type, name).default_value.value_or(Null{});
}

Value Input::scalar(Reader input, std::string_view type, std::string_view name) {
    const FieldDefinition* field;
    try { field = &rows_.definition(type, name); }
    catch (const std::out_of_range&) {
        throw asc::Error(input.position(), "unmapped PCB ASC field: " + std::string(name));
    }
    return field_value(input, *field);
}

void Input::mapped(Fields& fields, std::string_view type, std::span<const settings::FieldName> names, Values& output) {
    for (const auto& [model, saved] : names)
        if (const auto input = take(fields, saved)) output.push_back({std::string(model), scalar(*input, type, model)});
}

void Input::named(Fields fields, std::string_view type, Values& output) {
    for (const auto& [spelling, input] : fields) {
        auto name = unicode::to_utf8(spelling);
        if (std::ranges::find(output, name, &NamedValue::name) != output.end())
            throw asc::Error(input.position(), "duplicate PCB ASC property: " + name);
        auto value = scalar(input, type, name);
        output.push_back({std::move(name), std::move(value)});
    }
}

void Input::panel(Node board, Fields& fields) {
    constexpr auto type = "PcbPanel";
    Values values;
    for (const auto group : settings::panel) mapped(fields, type, group, values);
    const bool positions = std::ranges::any_of(settings::panel_tabs, [&](const auto& name) { return fields.contains(name.saved); });
    if (values.empty() && !positions) return;
    const auto panel = rows_.append(type, board, "Panel", values);
    for (const auto& [model, saved] : settings::panel_tabs) if (auto field = take(fields, saved)) {
        const auto tabs = rows_.append("PcbPanelTabPositions", panel, model);
        while (field->next_kind() == Kind::open) {
            field->begin(u"pt");
            const auto position = length(*field);
            field->end();
            (void)rows_.append("PcbPanelTabPosition", tabs, "Item", {{"Position", position}});
        }
        field->end();
    }
}

void Input::markings(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbGlobalUserFields", board, "Userfields_Global");
    while (field->next_kind() == Kind::open) {
        const auto name = *field->begin();
        if (name != u"Userfield" && name != u"UserField") throw asc::Error(field->position(), "expected a PCB global user field");
        auto properties = index_fields(*field);
        field->end();
        if (const auto key = take(properties, u"Value")) (void)read_field(*key, &Reader::text);
        Values values;
        named(std::move(properties), "PcbGlobalUserField", values);
        (void)rows_.append("PcbGlobalUserField", collection, "UserField", values);
    }
    field->end();
}

void Input::variants(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbAssemblyVariants", board, "AssemblyVariants");
    while (field->next_kind() == Kind::open) {
        field->begin(u"AssemblyVariant");
        const auto name = std::u16string(field->text());
        field->end();
        variants_.push_back(rows_.append("PcbAssemblyVariant", collection, "AssemblyVariant", {{"Name", name}}));
    }
    field->end();
}

void Input::document_settings(Node board, Fields& fields) {
    Fields options;
    const auto settings_input = take(fields, u"Settings");
    if (settings_input) {
        auto input = *settings_input;
        options = index_fields(input);
        input.end();
    }
    bool discarded = false;
    for (const auto name : {u"ShowText", u"TextAlign", u"ShowText2", u"TextAlign2"}) if (const auto value = take(fields, name)) {
        (void)read_field(*value, &Reader::strict_integer);
        discarded = true;
    }
    for (const auto name : {u"UnitsMM", u"UnitsMIL", u"UnitsINCH", u"AssyPatMarkings"}) if (const auto value = take(options, name)) {
        (void)read_field(*value, &Reader::boolean);
        discarded = true;
    }
    if (discarded && diagnostics_.report) diagnostics_.report->notices.push_back({
        "asc-display-compatibility", "asc", "Consumed redundant ASC display fields.", {},
        "Current named markings and the root unit selection remain authoritative.", Severity::info,
        Operation::import_, diagnostics_.file, diagnostics_.label});

    Values values;
    mapped(fields, "PcbSheetSettings", settings::sheet_size, values);
    mapped(options, "PcbSheetSettings", settings::sheet_display, values);
    if (!values.empty()) (void)rows_.append("PcbSheetSettings", board, "SheetSettings", values);

    Values display, layer_panel, routing;
    for (const auto group : settings::display) mapped(options, "PcbSettings", group, display);
    mapped(fields, "PcbLayerPanel", settings::layer_panel, layer_panel);
    mapped(options, "PcbRoutingSettings", settings::routing, routing);
    if (const auto field = take(options, u"TraceWidth")) routing_width_ = read_field(*field, length);
    if (const auto field = take(options, u"TraceClearance")) routing_clearance_ = read_field(*field, length);
    if (settings_input || !layer_panel.empty()) {
        const auto owner = rows_.append("PcbSettings", board, "Settings", display);
        if (!layer_panel.empty()) (void)rows_.append("PcbLayerPanel", owner, "LayerPanel", layer_panel);
        if (!routing.empty() || routing_width_ || routing_clearance_)
            (void)rows_.append("PcbRoutingSettings", owner, "Routing", routing);
    }

    values.clear();
    mapped(options, "PcbConnectivityCheck", settings::connectivity, values);
    if (!values.empty()) (void)rows_.append("PcbConnectivityCheck", board, "ConnectivityCheck", values);
    design_rules(board, options);
    reject_remaining(options);
}

void Input::design_rules(Node board, Fields& fields) {
    constexpr auto type = "PcbDesignRules";
    Values values;
    for (const auto group : settings::drc) mapped(fields, type, group, values);
    auto clearances = take(fields, u"DRC_LayClearances");
    auto sizes = take(fields, u"DRC_LaySizes");
    if (values.empty() && !clearances && !sizes) return;
    const auto profile = rows_.append(type, board, "DRC", values);
    const bool uniform = std::get<bool>(current(profile, type, "AllLayers"));
    const auto append = [&](std::string_view row_type, Node parent, std::string_view kind, std::size_t index,
                            const Values& properties, std::size_t where) -> std::optional<Node> {
        if (uniform && index > 0) return {};
        if (!uniform && index >= layers_.size()) throw asc::Error(where, "PCB ASC design rules exceed the copper stack");
        const auto row = rows_.append(row_type, parent, kind, properties);
        if (!uniform) rows_.resolve(row, "Layer", layers_[index]);
        return row;
    };
    if (clearances) {
        const auto collection = rows_.append("PcbDrcLayerClearances", profile, "LayClearances");
        std::size_t index = 0;
        while (clearances->next_kind() == Kind::open) {
            clearances->begin(u"DRC_LayClearance");
            Values details;
            Fields flags;
            std::size_t detail_index = 0;
            while (clearances->next_kind() == Kind::open) {
                const auto key = *clearances->begin();
                if (key != u"pt") {
                    if (!flags.emplace(key, *clearances).second)
                        throw asc::Error(clearances->position(), "duplicate PCB ASC clearance field");
                    clearances->discard_record_body();
                    continue;
                }
                if (detail_index >= std::size(drc_clearance_columns))
                    throw asc::Error(clearances->position(), "PCB ASC clearance has extra detail rows");
                for (const auto name : drc_clearance_columns[detail_index++]) {
                    const auto value = length(*clearances);
                    if (!name.empty()) details.push_back({std::string(name), value});
                }
                clearances->end();
            }
            if (detail_index != std::size(drc_clearance_columns))
                throw asc::Error(clearances->position(), "PCB ASC clearance requires six detail rows");
            clearances->end();
            values.clear();
            mapped(flags, "PcbDrcLayerClearance", settings::drc_clearance, values);
            reject_remaining(flags);
            if (const auto row = append("PcbDrcLayerClearance", collection, "LayClearance", index++, values, clearances->position()))
                (void)rows_.append("PcbDrcClearanceDetails", *row, "ClearanceDetails", details);
        }
        clearances->end();
    }
    if (sizes) {
        const auto collection = rows_.append("PcbDrcLayerSizes", profile, "LaySizes");
        std::size_t index = 0;
        while (sizes->next_kind() == Kind::open) {
            sizes->begin(u"DRC_LaySize");
            values.clear();
            for (const auto name : settings::drc_sizes) values.push_back({std::string(name), length(*sizes)});
            sizes->end();
            (void)append("PcbDrcLayerSize", collection, "LaySize", index++, values, sizes->position());
        }
        sizes->end();
    }
}

void Input::outline(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto points = rows_.append("PcbOutlinePoints", board, "Points");
    while (field->next_kind() == Kind::open) {
        field->begin(u"pt");
        const auto x = length(*field), y = length(*field);
        const auto arc = field->boolean();
        field->end();
        (void)rows_.append("PcbOutlinePoint", points, "pt", {{"X", x}, {"Y", y}, {"Arc", arc}});
    }
    field->end();
}

void Input::copper(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbCopperLayers", board, "Layers");
    while (field->next_kind() == Kind::open) {
        field->begin(u"Name");
        const auto where = field->position();
        const auto kind = field->next_kind();
        std::u16string name;
        if (kind == Kind::atom || kind == Kind::text) name = field->literal();
        std::ranges::replace(name, u'!', u' ');

        Fields properties;
        std::optional<double> radius;
        while (field->next_kind() == Kind::open) {
            const auto key = *field->begin();
            if (key == u"HoleSize" || key == u"HoleRing") {
                radius = length(*field) / (key == u"HoleSize" ? 2. : 1.);
                field->end();
                continue;
            }
            if (!properties.emplace(key, *field).second) throw asc::Error(field->position(), "duplicate PCB ASC copper-layer field");
            field->discard_record_body();
        }
        field->end();
        (void)read_field(require(properties, u"Number", where), &Reader::strict_integer);
        const auto net = take(properties, u"NetNumber");
        Values values{{"Name", std::move(name)}};
        if (radius) values.push_back({"HoleRing", *radius});
        named(std::move(properties), "PcbCopperLayer", values);
        const auto layer = rows_.append("PcbCopperLayer", collection, "Layer", values);
        if (net) if (const auto key = read_field(*net, &Reader::strict_integer); key >= 0) planes_.push_back({layer, key, where});
        layers_.push_back(layer);
    }
    field->end();
}

void Input::non_signals(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbNonSignalLayers", board, "NonSignals");
    while (field->next_kind() == Kind::open) {
        field->begin(u"NonSignal");
        const auto name = field->text();
        const auto color = field->strict_integer();
        const auto key = field->strict_integer();
        const auto side = field->strict_integer();
        field->end();
        if (key >= 0 && static_cast<std::uint64_t>(key) != custom_.size()) custom_keys_positional_ = false;
        custom_keys_.push_back(key);
        custom_.push_back(rows_.append("PcbNonSignalLayer", collection, "NonSignal",
            {{"Name", std::u16string(name)}, {"Color", color}, {"Side", side}}));
    }
    field->end();
}

std::optional<Node> Input::custom_layer(std::int64_t key) const {
    if (key < 0) return {};
    const auto index = static_cast<std::uint64_t>(key);
    if (index < custom_.size() && (custom_keys_[index] == key || (custom_keys_positional_ && custom_keys_[index] < 0)))
        return custom_[index];
    const auto saved = std::ranges::find(custom_keys_, key);
    if (saved == custom_keys_.end()) return {};
    return custom_[static_cast<std::size_t>(saved - custom_keys_.begin())];
}

void Input::dimensions(Node board, std::optional<Reader> input, const PcbDimensionLookup& lookup) {
    if (!input) return;
    constexpr auto type = "PcbDimension";
    constexpr auto normal_layer = std::int64_t{13};
    const auto collection = rows_.append("PcbDimensions", board, "Dimensions");
    PcbDimensionImport imported;
    std::vector<Node> discarded;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Dimension");
        const auto where = input->position();
        auto properties = index_fields(*input);
        input->end();
        const auto enabled = take(properties, u"Enabled");
        if (enabled && !read_field(*enabled, &Reader::boolean)) continue;
        const auto kind = key(properties, u"Type", 0);
        const auto layer = key(properties, u"Layer", 0);
        const auto group = key(properties, u"Group");
        const auto layer_input = take(properties, u"NonSignal");
        const auto endpoint = [&](const std::u16string& side) {
            return LibraryEndpoint{key(properties, u"Connected" + side), key(properties, u"Object" + side, 0),
                key(properties, u"SubObject" + side, 0), key(properties, u"Point" + side, 0)};
        };
        const std::array ends{endpoint(u"1"), endpoint(u"2")};
        Values values{{"Enabled", true}, {"Type", kind}, {"Layer", layer}, {"Anchor1", Null{}}, {"Anchor2", Null{}}};
        named(std::move(properties), type, values);
        const auto dimension = rows_.append(type, collection, "Dimension", values);
        if (!imported.bind(rows_, board, dimension, ends, lookup)) {
            discarded.push_back(dimension);
            continue;
        }
        bind_document_graphic(dimension, type, layer, group, layer_input, custom_drawing_layer, normal_layer, where);
    }
    input->end();
    if (!discarded.empty()) rows_.assembler().erase_closed_subtrees(discarded);
    imported.report(diagnostics_, "asc");
}

void Input::bind_document_graphic(Node node, std::string_view type, std::int64_t layer, std::int64_t group,
        std::optional<Reader> custom, std::int64_t custom_family, std::int64_t fallback, std::size_t where) {
    if (group >= 0) {
        const auto selected = groups_.find(group);
        if (selected == groups_.end()) throw asc::Error(where, "unavailable PCB ASC documentation group");
        rows_.resolve(node, "Group", selected->second);
    }
    if (!custom) return;
    const auto saved = read_field(*custom, &Reader::strict_integer);
    if (const auto target = custom_layer(saved)) rows_.resolve(node, "NonSignalLayer", *target);
    else if (layer == custom_family) {
        if (custom_.empty()) rows_.update(type, node, {{"Layer", fallback}});
        else rows_.resolve(node, "NonSignalLayer", custom_.back());
        ++normalized_document_layers_;
    } else if (saved >= 0 && !(saved == 0 && custom_.empty())) {
        rows_.update(type, node, {{"NonSignalLayer", UnresolvedReference{{{"Index", saved}}}}});
        ++unavailable_document_layers_;
    }
}

void Input::document_graphic_notices() const {
    if (auto* report = diagnostics_.report) {
        if (normalized_document_layers_) report->notices.push_back({"non-signal-layer-normalization", "asc",
            "Replaced unavailable active custom layers on board documentation.", {}, {}, Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
        if (unavailable_document_layers_) report->notices.push_back({"unresolved-non-signal-layer", "asc",
            "Retained unavailable remembered custom layers on board documentation.", {}, "Assign NonSignalLayer to repair the selection.",
            Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
}

void Input::table_grid(Node table, Fields& fields, std::size_t where) {
    const auto axis = [&](std::u16string_view saved, std::string_view list, std::string_view item, std::string_view name) {
        auto input = require(fields, saved, where);
        const auto owner = rows_.append(list, table, unicode::to_utf8(saved));
        std::size_t count = 0;
        while (input.next_kind() == Kind::open) {
            input.begin(u"pt");
            const auto size = length(input);
            input.end();
            (void)rows_.append(item, owner, "pt", {{std::string(name), size}});
            ++count;
        }
        input.end();
        return count;
    };
    const auto columns = axis(u"ColWidths", "ColumnWidths", "ColumnWidth", "Width");
    const auto height = axis(u"RowHeights", "RowHeights", "RowHeight", "Height");
    auto input = require(fields, u"Cells", where);
    if (input.count() != columns) throw asc::Error(input.position(), "PCB ASC cell header disagrees with table width");
    const auto cells = rows_.append("TableCells", table, "Cells");
    std::size_t index = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Cell");
        if (!height || index / height >= columns || input.count() != height ||
                input.count() != index / height || input.count() != index % height)
            throw asc::Error(input.position(), "invalid PCB ASC table cell position");
        Values values;
        for (const auto name : {"X1", "Y1", "X2", "Y2"}) values.push_back({name, length(input)});
        auto fields = index_fields(input);
        auto content = std::u16string(read_field(require(fields, u"Text", input.position()), &Reader::text));
        if (auto lines = take(fields, u"TextLines")) {
            content.clear();
            bool first = true;
            while (lines->next_kind() == Kind::open) {
                lines->begin(u"TextLine");
                if (!first) content.push_back(u'\n');
                first = false;
                content.append(lines->text());
                lines->end();
            }
            lines->end();
        }
        normalize_cell_text(content);
        values.push_back({"Text", std::move(content)});
        named(std::move(fields), "Cell", values);
        input.end();
        (void)rows_.append("Cell", cells, "Cell", values);
        ++index;
    }
    if (height && (index % height || index / height != columns))
        throw asc::Error(input.position(), "PCB ASC table cells do not fill their grid");
    input.end();
}

void Input::table_update(Node table, Fields& fields, std::size_t& unresolved) {
    constexpr auto type = "PcbTableUpdate";
    const auto variant = key(fields, u"DocSettings_AssemblyVariant", 0);
    Values values;
    mapped(fields, type, settings::table_update, values);
    const auto update = rows_.append(type, table, "AutoUpdate", values);
    if (variant != 0 || !variants_.empty())
        bind_pcb_position(rows_, update, type, "Variant", variants_, variant, unresolved);
    const auto columns = rows_.append("PcbTableUpdateColumns", update, "Columns");
    if (auto input = take(fields, u"DocSettings_Columns")) {
        for (auto count = input->count(); count; --count) {
            input->begin(u"DocSettings_Column");
            auto properties = index_fields(*input);
            input->end();
            rename(properties, u"Align", u"TextAlign");
            values.clear();
            named(std::move(properties), "PcbTableUpdateColumn", values);
            (void)rows_.append("PcbTableUpdateColumn", columns, "Column", values);
        }
        input->end();
    }
}

void Input::table_rows(Node table, std::optional<Reader> input, std::span<const Node> components, std::size_t& unresolved) {
    const auto collection = rows_.append("PcbTableComponentRows", table, "RowComponents");
    if (!input) return;
    for (auto count = input->count(); count; --count) {
        input->begin(u"RowCom");
        const auto row = rows_.append("PcbTableComponentRow", collection, "Row");
        for (auto members = input->count(); members; --members) {
            input->begin(u"pt");
            const auto saved = input->strict_integer();
            input->end();
            constexpr auto type = "PcbTableRowComponent";
            const auto member = rows_.append(type, row, "Item");
            bind_pcb_position(rows_, member, type, "Component", components, saved, unresolved);
        }
        input->end();
    }
    input->end();
}

void Input::tables(Node board, std::optional<Reader> input, const PlacedPads& placed) {
    if (!input || input->next_kind() == Kind::close) return;
    constexpr auto type = "PcbTable";
    const auto tables = rows_.append("PcbTables", board, "Tables");
    std::vector<Node> components;
    components.reserve(placed.placements.size());
    for (const auto& placement : placed.placements) components.push_back(placement.component);
    std::size_t missing_variants = 0, missing_components = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Table");
        const auto where = input->position();
        auto fields = index_fields(*input);
        input->end();
        const auto enabled = take(fields, u"Enabled");
        if (enabled && !read_field(*enabled, &Reader::boolean)) continue;
        const auto layer = key(fields, u"Layer", 0), group = key(fields, u"Group");
        const auto custom = take(fields, u"NonSignal");
        const auto table = rows_.append(type, tables, "Table", {{"Enabled", true}, {"Layer", layer}});
        table_grid(table, fields, where);
        table_update(table, fields, missing_variants);
        table_rows(table, take(fields, u"Row_Components"), components, missing_components);
        Values values;
        named(std::move(fields), type, values);
        rows_.update(type, table, values);
        bind_document_graphic(table, type, layer, group, custom, 4, 0, where);
    }
    input->end();
    if (auto* report = diagnostics_.report) {
        if (missing_components) report->notices.push_back({"unresolved-table-component", "asc", "Table rows refer to unavailable components.",
            {}, "Assign a current component or clear the selection.", Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (missing_variants) report->notices.push_back({"unresolved-assembly-variant", "asc", "Table settings refer to unavailable named variants.",
            {}, "Assign a current variant or clear the selection.", Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
}

void Input::visibility(Fields& fields) {
    auto visible = take(fields, u"LayerPanel_NonSignal");
    if (!visible) return;
    std::size_t layer = 0;
    while (visible->next_kind() == Kind::open) {
        visible->begin(u"pt");
        const auto show = visible->boolean();
        visible->end();
        if (layer < custom_.size()) rows_.update("PcbNonSignalLayer", custom_[layer], {{"Visible", show}});
        ++layer;
    }
    visible->end();
}

void Input::via_styles(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbViaStyles", board, "ViaStyles");
    while (field->next_kind() == Kind::open) {
        field->begin(u"ViaStyle");
        const auto where = field->position();
        const auto name = field->text();
        const auto through = field->boolean();
        const auto size = length(*field), hole = length(*field);
        auto first = field->strict_integer(), last = field->strict_integer();
        field->end();
        const auto via = rows_.append("PcbViaStyle", collection, "ViaStyle",
            {{"Name", std::u16string(name)}, {"Size", size}, {"HoleSize", hole}});
        if (!through) {
            last = std::min(last, static_cast<std::int64_t>(layers_.size()) - 1);
            if (last < 1) throw asc::Error(where, "PCB ASC via span does not identify two copper layers");
            first = std::min(first, last - 1);
            if (first < 0) throw asc::Error(where, "PCB ASC via span does not identify two copper layers");
            rows_.resolve(via, "SpanFrom", layers_[static_cast<std::size_t>(first)]);
            rows_.resolve(via, "SpanTo", layers_[static_cast<std::size_t>(last)]);
        }
        vias_.push_back(via);
    }
    field->end();
}

void Input::stack(Node board, std::optional<Reader> field) {
    const auto collection = rows_.append("PcbLayerStackItems", board, "LayerStackItems");
    if (!field) return initialize_pcb_stack(rows_, board, collection);
    const auto stack_name = field->text();
    const auto count = field->count();
    if (count) rows_.update("Board", board, {{"LayerStackName", std::u16string(stack_name)}});
    for (auto i = count; i; --i) {
        field->begin(u"pt");
        const auto where = field->position();
        const auto layer = field->strict_integer();
        const auto name = field->text();
        const auto type = field->strict_integer();
        const auto variable = field->boolean();
        const auto thickness = length(*field), constant = length(*field), width = length(*field);
        field->end();
        if ((type < 2) != (layer >= 0) || (layer >= 0 && static_cast<std::uint64_t>(layer) >= layers_.size()))
            throw asc::Error(where, "PCB ASC stackup material does not match a current copper layer");
        const auto item = rows_.append("PcbLayerStackItem", collection, "LayerStackItem");
        if (layer >= 0) rows_.resolve(item, "Layer", layers_[static_cast<std::size_t>(layer)]);
        (void)rows_.append("PcbLayerMaterial", item, "Material", {{"Name", std::u16string(name)},
            {"VariableThickness", variable}, {"Thickness", thickness}, {"Constant", constant}, {"TraceWidth", width}});
    }
    field->end();
    if (!count) initialize_pcb_stack(rows_, board, collection);
}

void Input::groups(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbGroups", board, "Groups");
    while (field->next_kind() == Kind::open) {
        field->begin(u"Group");
        const auto where = field->position();
        const auto key = field->strict_integer();
        const auto x = length(*field), y = length(*field);
        const auto enabled = field->boolean(), selected = field->boolean();
        (void)field->boolean();
        field->end();
        const auto group = rows_.append("PcbGroup", collection, "Group",
            {{"X", x}, {"Y", y}, {"Enabled", enabled}, {"Selected", selected}});
        if (!groups_.emplace(key, group).second) throw asc::Error(where, "duplicate PCB ASC group key");
    }
    field->end();
}

void Input::hierarchy(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("SchematicHierarchySheets", board, "HierarchySheets");
    while (field->next_kind() == Kind::open) {
        field->begin(u"HSheet");
        const auto name = field->text();
        const auto number = field->strict_integer();
        const auto sheet = rows_.append("SchematicHierarchySheet", collection, "HSheet", {{"Name", std::u16string(name)}, {"Number", number}});
        const auto blocks = rows_.append("SchematicHierarchyBlocks", sheet, "UpdateIds");
        while (field->next_kind() == Kind::open) {
            field->begin(u"pt");
            const auto id = field->strict_integer();
            const auto label = field->text();
            field->end();
            const auto block = rows_.append("SchematicHierarchyBlock", blocks, "UId", {{"Id", id}, {"Name", std::u16string(label)}});
            index_pcb_hierarchy_block(blocks_, id, block);
        }
        field->end();
    }
    field->end();
}

void Input::classes(Node board, std::optional<Reader> field) {
    if (!field) return;
    const auto collection = rows_.append("PcbNetClasses", board, "NetClasses");
    while (field->next_kind() == Kind::open) {
        field->begin(u"NetClass");
        Values values{{"Name", std::u16string(field->text())}};
        auto properties = index_fields(*field);
        field->end();
        const auto rules = take(properties, u"LayProperties");
        rename(properties, u"ViaStyle", u"AllowedVias");
        auto allowed = take(properties, u"AllowedVias");
        auto route = take(properties, u"RouteLayers");
        for (const auto name : {u"MinLength", u"MaxLength"})
            if (const auto cached = take(properties, name)) (void)read_field(*cached, length);
        rename(properties, u"RouteParity", u"RoutePriority");
        rename(properties, u"ParityValue", u"PriorityValue");
        named(std::move(properties), "PcbNetClass", values);
        const auto owner = rows_.append("PcbNetClass", collection, "NetClass", values);
        classes_.push_back(owner);
        if (rules) class_properties(owner, *rules, std::get<bool>(current(owner, "PcbNetClass", "AllLayers")),
            std::get<std::int64_t>(current(owner, "PcbNetClass", "Type")) == 1);
        if (allowed) {
            const auto choices = rows_.append("PcbAllowedVias", owner, "AllowedVias");
            while (allowed->next_kind() == Kind::open) {
                allowed->begin(u"pt");
                const auto where = allowed->position();
                const auto key = allowed->strict_integer();
                allowed->end();
                if (key < 0 || static_cast<std::uint64_t>(key) >= vias_.size())
                    throw asc::Error(where, "unavailable allowed PCB ASC via style");
                const auto choice = rows_.append("PcbAllowedVia", choices, "ViaStyle");
                rows_.resolve(choice, "Via", vias_[static_cast<std::size_t>(key)]);
            }
            allowed->end();
        }
        if (route) {
            const auto choices = rows_.append("PcbRouteLayers", owner, "RouteLayers");
            std::size_t index = 0;
            while (route->next_kind() == Kind::open) {
                route->begin(u"pt");
                const auto enabled = route->boolean();
                route->end();
                if (index >= layers_.size()) throw asc::Error(route->position(), "PCB ASC route-layer flags exceed the copper stack");
                const auto choice = rows_.append("PcbRouteLayer", choices, "Item", {{"Enabled", enabled}});
                rows_.resolve(choice, "Layer", layers_[index++]);
            }
            route->end();
        }
    }
    field->end();
    if (!classes_.empty()) rows_.resolve(board, "DefaultClass", classes_.front());
}

void Input::class_properties(Node owner, Reader input, bool uniform, bool differential) {
    const auto collection = rows_.append("PcbClassLayerProperties", owner, "LayProperties");
    std::size_t index = 0;
    while (input.next_kind() == Kind::open) {
        input.begin(u"LayProperty");
        auto fields = index_fields(input);
        input.end();
        const auto details = take(fields, u"ClearDetails");
        auto width = fields.extract(u"MinWidth");
        rename(fields, u"MaxWidth", u"MinWidth");
        if (!width.empty()) { width.key() = u"MaxWidth"; fields.insert(std::move(width)); }
        Values values;
        named(std::move(fields), "PcbClassLayerProperty", values);
        if (!uniform && index >= layers_.size()) throw asc::Error(input.position(), "PCB ASC class properties exceed the copper stack");
        std::optional<Node> row;
        if (!uniform || index == 0) {
            row = rows_.append("PcbClassLayerProperty", collection, "LayProperty", values);
            if (!uniform) rows_.resolve(*row, "Layer", layers_[index]);
            constexpr auto type = "PcbClassLayerProperty";
            const bool first = classes_.size() == 1 && index == 0;
            const auto apply = [&](const char* name, std::optional<double> preference, bool default_slot) {
                if (preference && ((default_slot && first) || differential)
                        && (!rows_.assembler().has(*row, rows_.field(type, name))
                            || rows_.number(type, *row, name) <= 0.))
                    rows_.update(type, *row, {{name, *preference}});
            };
            apply("Width", routing_width_, true);
            apply("Clearance", routing_clearance_, true);
            apply("DifClearance", routing_clearance_, false);
        }
        if (details) class_details(row, *details);
        ++index;
    }
    input.end();
}

void Input::class_details(std::optional<Node> row, Reader input) {
    Values values;
    for (const auto& columns : class_clearance_columns) {
        input.begin(u"pt");
        for (const auto name : columns) {
            const auto value = length(input);
            if (row && !name.empty()) values.push_back({std::string(name), value});
        }
        input.end();
    }
    input.end();
    if (row) (void)rows_.append("PcbClassClearanceDetails", *row, "ClearanceDetails", values);
}

void Input::matrix(Node board, std::optional<Reader> field) {
    if (!field) return;
    const std::uint64_t dimension = field->count();
    const auto collection = rows_.append("PcbClassClearances", board, "ClassClearances");
    std::unordered_set<std::uint64_t> cells;
    while (field->next_kind() == Kind::open) {
        field->begin(u"Cell");
        const auto where = field->position();
        const auto row = field->strict_integer(), column = field->strict_integer();
        const auto uniform = field->boolean();
        if (row < 0 || column < 0 || static_cast<std::uint64_t>(row) >= dimension || static_cast<std::uint64_t>(column) >= dimension)
            throw asc::Error(where, "PCB ASC class clearance cell is outside its matrix");
        const auto first = static_cast<std::size_t>(row), second = static_cast<std::size_t>(column);
        if (!cells.insert(first * dimension + second).second) throw asc::Error(where, "duplicate PCB ASC class clearance cell");
        std::optional<Node> rule, layer_rows;
        if (first < classes_.size() && second <= first) {
            rule = rows_.append("PcbClassClearance", collection, "Cell", {{"AllLayers", uniform}});
            rows_.resolve(*rule, "Class1", classes_[first]);
            rows_.resolve(*rule, "Class2", classes_[second]);
            if (!uniform) layer_rows = rows_.append("PcbLayerClearances", *rule, "LayerClearances");
        }
        std::size_t index = 0;
        while (field->next_kind() == Kind::open) {
            field->begin(u"pt");
            const auto stored = length(*field);
            field->end();
            const auto value = stored == -1. ? Value{Null{}} : Value{stored};
            if (rule && uniform && index == 0) rows_.update("PcbClassClearance", *rule, {{"Clearance", value}});
            if (layer_rows) {
                if (index >= layers_.size()) throw asc::Error(where, "PCB ASC class clearance exceeds the copper stack");
                const auto layer = rows_.append("PcbLayerClearance", *layer_rows, "LayerClearance", {{"Clearance", value}});
                rows_.resolve(layer, "Layer", layers_[index]);
            }
            ++index;
        }
        field->end();
    }
    field->end();
    if (cells.size() != dimension * dimension) throw asc::Error(field->position(), "PCB ASC class clearance matrix is incomplete");
}

void Input::design_checks(Node board, Reader input, const PcbCheckLookup& lookup) {
    const auto collection = rows_.append("PcbDesignErrors", board, "DesignErrors");
    PcbCheckImport importer;
    std::size_t unavailable = 0; // The shared importer reports these qualification issues.
    while (input.next_kind() == Kind::open) {
        input.begin(u"DesignError");
        const auto where = input.position();
        auto fields = index_fields(input);
        input.end();
        const auto enabled = take(fields, u"Enabled");
        if (enabled && !read_field(*enabled, &Reader::boolean)) continue;
        const auto rule_layer = key(fields, u"RuleLayer");
        const std::array classes{key(fields, u"ObjectNetClass1"), key(fields, u"ObjectNetClass2")};
        const auto target = [&](const std::u16string& suffix) {
            return PcbCheckTarget{key(fields, u"Object" + suffix), key(fields, u"SubObject" + suffix),
                key(fields, u"Point" + suffix), key(fields, u"ExtObject" + suffix)};
        };
        const std::array targets{target(u"1"), target(u"2")};
        auto mask = take(fields, u"Layers");
        Values values{{"Enabled", true},
            {"ObjectType1", pcb_check_from_file(key(fields, u"ObjectType1"))},
            {"ObjectType2", pcb_check_from_file(key(fields, u"ObjectType2"))}};
        constexpr auto type = "PcbDesignError";
        named(std::move(fields), type, values);
        const auto row = rows_.append(type, collection, "DesignError", values);
        bind_pcb_position(rows_, row, type, "RuleLayer", layers_, rule_layer, unavailable);
        bind_pcb_position(rows_, row, type, "NetClass1", classes_, classes[0], unavailable);
        bind_pcb_position(rows_, row, type, "NetClass2", classes_, classes[1], unavailable);
        const auto choices = rows_.append("PcbErrorLayers", row, "Layers");
        if (mask) {
            const auto count = mask->count();
            for (std::uint32_t i = 0; i < count; ++i) {
                mask->begin(u"pt");
                const auto active = mask->boolean();
                mask->end();
                if (active) bind_pcb_position(rows_, rows_.append("PcbErrorLayer", choices, "Layer"), "PcbErrorLayer",
                    "Layer", layers_, i, unavailable);
            }
            mask->end();
        }
        try { importer.bind(rows_, row, targets, lookup); }
        catch (const ReferenceError& issue) { throw asc::Error(where, issue.what()); }
    }
    input.end();
    importer.report(diagnostics_, "asc");
}

void Input::length_rules(Node board, std::optional<Reader> main, std::optional<Reader> input,
        PlacedPads& pads, const GraphicKeys& nets, std::vector<PcbImportLengthScope>* check_scopes) {
    if (!main && !input) return;
    struct Policy {
        std::u16string name;
        double fixed, delta;
        std::optional<std::size_t> net_class;
    };
    const auto header = [&](Reader& saved) {
        Policy rule{saved.text(), length(saved), length(saved), {}};
        // These compatibility flags summarize saved results. Current rows
        // determine AnyError after obsolete connections are removed.
        (void)saved.boolean();
        (void)saved.boolean();
        const auto selected = saved.strict_integer(), kind = saved.strict_integer();
        if (kind == 1) {
            if (selected < 0 || static_cast<std::uint64_t>(selected) >= classes_.size())
                throw asc::Error(saved.position(), "unavailable PCB ASC length-rule class");
            rule.net_class = static_cast<std::size_t>(selected);
        } else if (kind != 0) throw asc::Error(saved.position(), "unsupported PCB ASC length-rule type");
        return rule;
    };
    const auto append_policy = [&](Node parent, std::string_view kind, const Policy& rule) {
        return rows_.append("PcbLengthRule", parent, kind,
            {{"Name", rule.name}, {"FixedLength", rule.fixed}, {"Delta", rule.delta}});
    };
    PcbLengthCleanup cleanup;
    const auto connections = [&](Reader& saved, std::optional<Node> owner, std::optional<std::size_t> net_class,
            PcbImportLengthScope* scope) {
        const auto collection = owner ? std::optional{rows_.append("PcbLengthConnections", *owner, "Rules")} : std::nullopt;
        if (scope) scope->owner = owner;
        const auto pad_at = [&](const PcbImportKey& selector) { return pads.find(selector.first, selector.second); };
        while (saved.next_kind() == Kind::open) {
            saved.begin(u"pt");
            const auto where = saved.position();
            const auto net = saved.strict_integer();
            const PcbSavedPadEnds ends{{{saved.strict_integer(), saved.strict_integer()}, {saved.strict_integer(), saved.strict_integer()}}};
            const auto measurement = length(saved);
            const auto error = saved.boolean();
            saved.end();
            if (collection) try {
                const auto node = append_pcb_length_connection(rows_, *collection, {net, ends, measurement, error}, pad_at, nets, net_class, cleanup);
                if (scope) scope->connections.push_back(node);
            } catch (const ReferenceError& issue) { throw asc::Error(where, issue.what()); }
        }
        saved.end();
    };
    if (main) {
        const auto rule = header(*main);
        const auto owner = append_policy(board, "MainLengthRule", rule);
        if (rule.net_class) rows_.resolve(owner, "Class", classes_[*rule.net_class]);
        connections(*main, owner, {}, nullptr);
    }
    if (input) {
        const auto list = rows_.append("PcbLengthRules", board, "LengthRules");
        struct ClassResult { Reader body; std::size_t ordinal; };
        std::vector<std::optional<ClassResult>> selected(classes_.size());
        std::size_t ordinal = 0;
        while (input->next_kind() == Kind::open) {
            input->begin(u"LengthRule");
            const auto rule = header(*input);
            const auto slot = ordinal++;
            auto* scope = check_scopes ? &check_scopes->emplace_back() : nullptr;
            if (!rule.net_class) {
                connections(*input, append_policy(list, "LengthRule", rule), {}, scope);
                continue;
            }
            const auto index = *rule.net_class;
            if (std::get<bool>(current(classes_[index], "PcbNetClass", "CheckLength"))) {
                if (selected[index]) ++cleanup.discarded_classes;
                selected[index] = ClassResult{*input, slot};
            } else ++cleanup.discarded_classes;
            connections(*input, {}, {}, nullptr);
        }
        input->end();
        for (std::size_t i = 0; i < selected.size(); ++i) if (auto& saved = selected[i]) {
            const auto owner = rows_.append("PcbClassLengthResults", classes_[i], "LengthResults");
            connections(saved->body, owner, i, check_scopes ? &(*check_scopes)[saved->ordinal] : nullptr);
        }
    }
    report_pcb_length_cleanup(diagnostics_, "asc", cleanup);
}

GraphicKeys Input::nets(Node board, std::optional<Reader> field, PlacedPads& pads, std::optional<Reader> pairs,
                 std::optional<Reader> archived, SavedRouteTargets* targets, bool keep_teardrops) {
    const auto collection = rows_.append("PcbNets", board, "Nets");
    GraphicKeys saved;
    RouteInput routing(rows_, pads, layers_, vias_, groups_, diagnostics_, pairs && pairs->next_kind() == Kind::open);
    if (field) {
        while (field->next_kind() == Kind::open) {
            field->begin(u"Net");
            const auto where = field->position();
            Values values{{"Name", std::u16string(field->text())}};
            auto fields = index_fields(*field);
            field->end();
            const auto key = read_field(require(fields, u"Number", where), &Reader::strict_integer);
            const auto rule = take(fields, u"NetClass");
            const auto selected = rule ? read_field(*rule, &Reader::strict_integer) : -1;
            PcbNetRoutingCopy routing_copy;
            if (const auto copy = take(fields, u"Width")) routing_copy.width = read_field(*copy, length);
            if (const auto copy = take(fields, u"Clearance")) routing_copy.clearance = read_field(*copy, length);
            for (const auto name : {u"ViaSize", u"ViaRing"})
                if (const auto copy = take(fields, name)) (void)read_field(*copy, length);
            if (const auto copy = take(fields, u"ThroughVia")) (void)read_field(*copy, &Reader::boolean);
            auto members = take(fields, u"Component");
            auto traces = take(fields, u"Lines");
            auto polygons = take(fields, u"Teardrops");
            auto teardrops = take_teardrop_fields(fields);
            rename(fields, u"HideConnections", u"HideRatlines");
            named(std::move(fields), "PcbNet", values);
            if (std::ranges::find(values, "Enabled", &NamedValue::name) == values.end())
                values.push_back({"Enabled", rows_.definition("PcbNet", "Enabled").default_value.value()});
            const auto net = rows_.append("PcbNet", collection, "Net", values);
            if (!rows_.boolean("PcbNet", net, "Enabled")) {
                rows_.assembler().erase_closed_subtrees(std::span{&net, 1});
                continue;
            }
            if (diagnostics_.report) net_routing_copies_.push_back(routing_copy);
            if (key < 0 || !saved.emplace(key, net).second) throw asc::Error(where, "invalid or duplicate PCB ASC net key");
            if (selected >= 0) {
                if (static_cast<std::uint64_t>(selected) >= classes_.size()) throw asc::Error(where, "unavailable PCB ASC net class");
                rows_.resolve(net, "Class", classes_[static_cast<std::size_t>(selected)]);
            }
            read_teardrop_fields(rows_, net, teardrops);
            routing.read(net, key, members, traces, polygons);
        }
        field->end();
    }
    routing.pair_records(board, pairs, false);
    routing.pair_records(board, archived, true);
    routing.bind(saved, classes_, targets, keep_teardrops);
    for (const auto& pad : pads.rows) if (!routing.includes(pad) && pad.net >= 0) {
        const auto net = saved.find(pad.net);
        if (net == saved.end()) throw asc::Error(0, "unavailable PCB ASC direct pad net");
        rows_.resolve(pad.pad, "DirectNet", net->second);
    }
    for (const auto& plane : planes_) {
        const auto target = saved.find(plane.key);
        if (target == saved.end()) throw asc::Error(plane.position, "unavailable PCB ASC plane net");
        rows_.resolve(plane.layer, "Net", target->second);
    }
    return saved;
}

} // namespace
} // namespace diptrace::detail

namespace diptrace::pcb {

std::span<const int> asc_read_versions() noexcept { return detail::pcb_asc_input_versions; }

Document read_asc(std::u16string_view input, const AscInputContext& context) {
    return read_asc(asc::Reader(input), context);
}
Document read_asc(asc::Reader input, const AscInputContext& context) {
    try {
        return detail::Input(context.diagnostics).decode(std::move(input));
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "asc", error.what(), {},
            {}, Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

} // namespace diptrace::pcb
