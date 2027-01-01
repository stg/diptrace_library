#include "pcb_asc_placement.hpp"
#include "pcb_teardrop_fields.hpp"

#include "pcb_import.hpp"
#include "pcb_import_frame.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"
#include "pad_defaults.hpp"

namespace diptrace::detail::pcb_asc {
namespace {
using namespace pcb_placement_frame;

std::vector<std::int64_t> positions(std::optional<Reader> input) {
    if (!input) return {};
    const auto count = input->count();
    std::vector<std::int64_t> values;
    for (std::uint32_t i = 0; i < count; ++i) {
        input->begin(u"pt");
        values.push_back(input->strict_integer());
        input->end();
    }
    input->end();
    return values;
}

void point_value(Fields& fields, std::u16string_view name, Value fallback, Values& output) {
    const auto value = take(fields, name);
    output.push_back({unicode::to_utf8(name), value ? Value{read_field(*value, length)} : std::move(fallback)});
}

bool flag(LibraryImport& rows, Node node, std::string_view type, std::string_view field, bool fallback) {
    return present(rows, node, type, field) ? rows.boolean(type, node, field) : fallback;
}
std::int64_t choice(LibraryImport& rows, Node node, std::string_view type, std::string_view field, std::int64_t fallback) {
    return present(rows, node, type, field) ? rows.integer(type, node, field) : fallback;
}

void placement_notice(const Diagnostics& diagnostics, std::size_t count, std::string rule,
                      std::string message, std::string recoverability) {
    if (count && diagnostics.report)
        diagnostics.report->notices.push_back({std::move(rule), "asc", std::move(message), {}, std::move(recoverability),
            Severity::warning, Operation::import_, diagnostics.file, diagnostics.label});
}
} // namespace

void PlacedPads::add(std::int64_t component, std::int64_t key, SavedPad pad) {
    const auto [entry, unique] = keys_.emplace(std::pair{component, key}, rows.size());
    if (!unique) entry->second.reset();
    rows.push_back(pad);
}

SavedPad* PlacedPads::find(std::int64_t component, std::int64_t key) {
    const auto entry = keys_.find({component, key});
    if (entry == keys_.end()) return nullptr;
    if (!entry->second) throw ReferenceError("ambiguous PCB ASC component and pad key");
    return &rows[*entry->second];
}

void PlacedPads::add_placement(std::int64_t key, Placement placed, std::optional<LocalFootprint> types) {
    const auto [entry, unique] = components_.emplace(key, placements.size());
    if (!unique) entry->second.reset();
    placements.push_back(placed);
    if (types) board_targets_.push_back(std::move(*types));
}

std::optional<std::size_t> PlacedPads::component_index(std::int64_t key) const {
    const auto found = components_.find(key);
    if (found == components_.end()) return {};
    if (!found->second) throw ReferenceError("ambiguous PCB ASC component key for a board annotation");
    return found->second;
}

std::optional<Node> PlacedPads::saved_check_hole(std::int64_t key, std::int64_t member) const {
    const auto index = component_index(key);
    if (!index || board_targets_.empty() || member < 0) return {};
    const auto& holes = board_targets_[*index].holes;
    return static_cast<std::uint64_t>(member) < holes.size() ? holes[static_cast<std::size_t>(member)] : std::nullopt;
}

std::optional<Node> PlacedPads::dimension_target(PcbDimensionTarget mode, std::int64_t component_key, std::int64_t member) const {
    const auto index = component_index(component_key);
    if (!index) return {};
    if (mode == PcbDimensionTarget::component) return placements[*index].component;
    if (board_targets_.empty() || member <= 0) return {};
    const auto& target = board_targets_[*index];
    const auto& members = mode == PcbDimensionTarget::pad ? target.pads :
        mode == PcbDimensionTarget::hole ? target.holes : target.shapes;
    if (static_cast<std::uint64_t>(member) + 1 >= members.size()) return {};
    return members[static_cast<std::size_t>(member)];
}

Fields take_teardrop_fields(Fields& properties) {
    Fields values;
    // Also recover net modes written with the pad spelling by older library builds.
    rename(properties, u"TearDrop_Trace", u"Teardrop_Trace");
    for (const auto& field : pcb_teardrop_fields)
        if (auto value = properties.extract(field.asc_name); !value.empty()) values.insert(std::move(value));
    return values;
}

void read_teardrop_fields(LibraryImport& rows, Node owner, Fields& properties) {
    constexpr auto type = "TeardropParameters";
    Values values;
    for (const auto& field : pcb_teardrop_fields)
        if (const auto value = take(properties, field.asc_name))
            add_field(values, rows.definition(type, field.name), *value);
    if (!values.empty() && !default_pcb_teardrop_fields(values)) (void)rows.append(type, owner, "TeardropParams", values);
}

PlacementInput::PlacementInput(LibraryImport& rows, std::span<const Node> layers, std::span<const Node> vias,
        std::span<const Node> variants, const std::unordered_map<std::int64_t, Node>& groups,
        const PcbHierarchyBlocks& blocks, const Diagnostics& diagnostics)
    : FootprintRows(rows), layers_(layers), vias_(vias), variants_(variants), groups_(groups), blocks_(blocks), diagnostics_(diagnostics) {}

PlacedPads PlacementInput::read(Node board, std::optional<Reader> input, bool keep_footprints) {
    keep_footprints_ = keep_footprints;
    rotate_markings_ = flag(rows_, board, "Board", "CompRotate", pcb_default_rotate_markings);
    if (const auto settings = rows_.child(board, "Settings"))
        show_fiducials_ = flag(rows_, *settings, "PcbSettings", "ShowCompFiducials", true);
    const auto collection = rows_.append("PcbComponents", board, "Components");
    if (input) {
        while (input->next_kind() == Kind::open) {
            input->begin(u"Component");
            component(*input, collection);
        }
        input->end();
    }
    report_pcb_hierarchy_paths(diagnostics_, "asc", unavailable_blocks_);
    imported_dimensions_.report(diagnostics_, "asc");
    if (normalized_objects_ && diagnostics_.report)
        diagnostics_.report->notices.push_back({"standalone-object-normalization", "asc",
            "Normalized standalone placement kinds and marking visibility.", {},
            "Current physical geometry and connectivity are retained.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
    placement_notice(diagnostics_, unavailable_variants_, "unresolved-assembly-variant",
        "Some component exclusions refer to unavailable assembly variants.", "The saved selectors remain available for repair.");
    placement_notice(diagnostics_, inconsistent_policies_, "inconsistent-internal-connection-policy",
        "Some saved pad policies no longer select one complete connected group.", "Current pad identities and explicit pad pairs remain.");
    return std::move(pads_);
}

void PlacementInput::component(Reader& input, Node collection) {
    const auto where = input.position();
    const auto name = input.next_kind() == Kind::text ? input.text() : input.literal();
    const auto kind = input.next_kind();
    const auto refdes = kind == Kind::atom || kind == Kind::text ? input.literal() : std::u16string{};
    auto source = index_fields(input);
    input.end();
    const auto enabled = take(source, u"Enabled");
    if (enabled && !read_field(*enabled, &Reader::boolean)) return;
    const auto component_key = read_field(require(source, u"Number", where), &Reader::strict_integer);
    if (component_key < 0) throw asc::Error(where, "negative PCB ASC component key");
    const auto pattern_name = read_field(require(source, u"Pattern", where), &Reader::text);
    const auto layer = key(source, u"ConnectedLayer"), via = key(source, u"ViaStyle"), group = key(source, u"Group");

    auto exclusions = take(source, u"AssemblyExclude");
    auto hierarchy = take(source, u"Hidden_Path");
    auto internal = take(source, u"InternalConnections");
    auto pairs = take(source, u"InternalConnection_Records");
    auto users = take(source, u"UserFields");
    auto suppliers = take(source, u"Suppliers");
    auto component_classes = take(source, u"Component_CategoryTypes");
    auto pattern_classes = take(source, u"Pattern_CategoryTypes");
    auto names = take(source, u"PossibleNames");
    auto pads = take(source, u"Pads"), drawings = take(source, u"Shapes"), holes = take(source, u"Holes");
    auto model_input = take(source, u"Model3D");
    auto terminals_input = take(source, u"PadTerminals"), outline = take(source, u"PadPoints");
    auto top_paste = take(source, u"PadMask_TopSegments"), bottom_paste = take(source, u"PadMask_BotSegments");
    auto local_dimensions = take(source, u"Dimensions");
    Values values{{"Enabled", true}, {"Name", std::u16string(name)}, {"RefDes", std::u16string(refdes)}};
    for (const auto position : {u"X", u"Y", u"Angle"}) point_value(source, position, 0., values);
    Values pattern_values{{"Name", std::u16string(pattern_name)}};
    for (const auto size : {u"Width", u"Height"}) point_value(source, size, .001, pattern_values);
    place_properties(std::move(source), values, pattern_values);
    const auto node = rows_.append(component_type, collection, "Component", values);
    const auto pattern = rows_.append(pattern_type, node, "Pattern", pattern_values);
    if (layer >= 0) bind_layer(node, layer, where);
    if (group >= 0) {
        const auto found = groups_.find(group);
        if (found == groups_.end()) throw asc::Error(where, "unavailable PCB ASC component group");
        rows_.resolve(node, "Group", found->second);
    }
    if (via >= 0) {
        if (static_cast<std::uint64_t>(via) >= vias_.size()) throw asc::Error(where, "unavailable PCB ASC placement via");
        rows_.resolve(node, "Via", vias_[static_cast<std::size_t>(via)]);
    }

    points(pattern, outline, "PadPoints", u"Type");
    paste(pattern, top_paste, "PadMask_TopSegments");
    paste(pattern, bottom_paste, "PadMask_BotSegments");
    terminals(pattern, terminals_input);
    std::vector<Node> matching_slots;
    std::optional<LocalFootprint> footprint;
    const bool has_local_dimensions = local_dimensions && local_dimensions->next_kind() == Kind::open;
    if (keep_footprints_ || has_local_dimensions) footprint.emplace();
    auto* dimension_targets = footprint ? &*footprint : nullptr;
    pad_slots_.clear();
    const auto first_pad = pads_.rows.size();
    read_pads(pattern, component_key, pads, matching_slots, dimension_targets);
    read_drawings(pattern, drawings, dimension_targets);
    read_holes(pattern, holes, dimension_targets);
    if (has_local_dimensions) {
        auto& holes = footprint->holes;
        const auto first_hole = holes.empty() ? std::nullopt : holes.front();
        const auto last_hole = holes.empty() ? std::nullopt : holes.back();
        // Local dimensions can select interior rows only.
        for (auto* slots : {&footprint->pads, &footprint->shapes, &holes}) if (!slots->empty()) {
            slots->front().reset();
            slots->back().reset();
        }
        dimensions(pattern, *local_dimensions, *footprint);
        if (!holes.empty()) {
            holes.front() = first_hole;
            holes.back() = last_hole;
        }
    } else {
        consume_empty(local_dimensions);
    }
    if (!keep_footprints_) footprint.reset();
    pads_.add_placement(component_key, {node, pattern, first_pad, pads_.rows.size()}, std::move(footprint));
    user_fields(node, users);
    choices(pattern, names);
    classifications(node, "Component_CategoryTypes", component_classes);
    classifications(pattern, "Pattern_CategoryTypes", pattern_classes);
    if (suppliers) {
        auto properties = index_fields(*suppliers);
        suppliers->end();
        values.clear();
        named(std::move(properties), "Suppliers", values);
        (void)rows_.append("Suppliers", node, "Suppliers", values);
    }

    const PhysicalRows body(rows_, pattern);
    const auto authored_type = rows_.integer(pattern_type, pattern, "Type");
    const auto physical_type = pcb_placement_kind(rows_, authored_type, matching_slots, body.drawings, body.holes);
    normalized_objects_ |= physical_type != authored_type;
    const bool standalone = physical_type == 15 || physical_type == static_via_type;
    rows_.update(pattern_type, pattern, {{"Type", physical_type}});
    if (standalone) initialize_pcb_standalone_origin(rows_, pattern);
    if (physical_type != static_via_type) model(pattern, model_input);

    const auto visibility = choice(rows_, node, component_type, "ShowFiducial", 0);
    std::optional<geometry::Bounds> bounds;
    std::optional<double> style_drill;
    if (physical_type == static_via_type && via >= 0 && !body.pads.empty()) {
        const auto style = vias_[static_cast<std::size_t>(via)];
        const auto pad = body.pads.front();
        (void)normalize_static_via(rows_, pattern, pad, style, layers_);
        style_drill = rows_.number("PcbViaStyle", style, "HoleSize");
        bounds = geometry::hole_bounds(xy(rows_, pad, pad_type), rows_.number("PcbViaStyle", style, "Size"));
    } else {
        bounds = footprint_bounds(rows_, body, physical_type, visibility == 1 || (visibility == 0 && show_fiducials_));
        size_pattern(rows_, pattern, bounds);
    }
    if (bounds) {
        const auto center = bounds->center();
        rebase_placement(rows_, node, pattern, body, center, !standalone, rotate_markings_);
        pads_.placements.back().printed_center = center;
    }
    const auto hidden = choice(rows_, node, component_type, "HiddenId", -1);
    if (!bind_pcb_hierarchy_path(rows_, node, blocks_, positions(hierarchy), hidden, physical_type, unavailable_blocks_))
        throw asc::Error(where, "PCB ASC hierarchy path does not end in the component identity");
    if (exclusions) {
        const auto list = rows_.append("PcbAssemblyExclusions", node, "AssemblyExclude");
        for (const auto selected : positions(exclusions)) if (!standalone) {
            const auto item = rows_.append("PcbAssemblyExclusion", list, "Item");
            bind_pcb_position(rows_, item, "PcbAssemblyExclusion", "Variant", variants_, selected, unavailable_variants_);
        }
    }
    if (!standalone) internal_connections(node, body.pads, pairs, internal);
    if (pcb_standalone_hidden_markings(physical_type))
        normalized_objects_ |= hide_pcb_standalone_markings(rows_, node);
    const auto bottom = flag(rows_, node, component_type, "BottomSide", false);
    for (const auto pad : matching_slots)
        if (rows_.integer(pad_type, pad, "PadShape_New") != 20 && rows_.boolean(pad_type, pad, "Standard") &&
                !matches_pad_defaults(rows_, pattern, pad, pattern_type, pad_type,
                    bottom != rows_.boolean(pad_type, pad, "Sided"), style_drill))
            rows_.update(pad_type, pad, {{"Standard", false}});
}

void PlacementInput::place_properties(Fields source, Values& component, Values& pattern) {
    for (const auto& [saved, reader] : source) {
        if (const auto field = component_fields_.find(saved); field != component_fields_.end()) {
            add_field(component, *field->second, reader);
            continue;
        }
        if (const auto field = pattern_fields_.find(saved); field != pattern_fields_.end()) {
            add_field(pattern, *field->second, reader);
            continue;
        }
        const auto name = unicode::to_utf8(saved);
        const FieldDefinition* field;
        try { field = &rows_.definition(component_type, name); }
        catch (const std::out_of_range&) {
            try { field = &rows_.definition(pattern_type, name); }
            catch (const std::out_of_range&) { throw asc::Error(reader.position(), "unmapped PCB ASC placement field: " + name); }
            pattern_fields_.emplace(saved, field);
            add_field(pattern, *field, reader);
            continue;
        }
        component_fields_.emplace(saved, field);
        add_field(component, *field, reader);
    }
}

void PlacementInput::named(Fields fields, std::string_view type, Values& values) {
    read_named_fields(rows_, fields, type, values);
}

void PlacementInput::bind_layer(Node node, std::int64_t layer, std::size_t where) {
    if (layer < 0 || static_cast<std::uint64_t>(layer) >= layers_.size()) throw asc::Error(where, "unavailable PCB ASC copper layer");
    rows_.resolve(node, "Layer", layers_[static_cast<std::size_t>(layer)]);
}

void PlacementInput::read_pads(Node pattern, std::int64_t component, std::optional<Reader> input,
                              std::vector<Node>& matching_slots, LocalFootprint* dimensions) {
    const auto collection = rows_.append("PcbPads", pattern, "Pads");
    if (!input) return;
    std::size_t position = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Pad");
        const auto where = input->position();
        (void)input->strict_integer(); // Header index does not address electrical members.
        const auto label = input->text(), name = input->text();
        const auto x = length(*input), y = length(*input);
        auto properties = index_fields(*input);
        input->end();
        const auto saved = key(properties, u"Number");
        if (dimensions) dimensions->pads.emplace_back();
        if (position++ == 0 || saved < 0 || input->next_kind() == Kind::close) continue;
        if (!pad_slots_.emplace(saved, pad_slots_.size()).second) throw asc::Error(where, "duplicate PCB ASC pad key");
        const auto net = key(properties, u"NetNumber");
        (void)key(properties, u"IntOwner"); // Rebuilt from the local pad connections.
        auto contour = take(properties, u"PadPoints");
        auto terminal = take(properties, u"PadTerminals"), hidden = take(properties, u"HideLayer");
        auto top_paste = take(properties, u"PadMask_TopSegments"), bottom_paste = take(properties, u"PadMask_BotSegments");
        auto blind = take(properties, u"BlindLayer"), spokes = take(properties, u"CustomSpokes");
        auto teardrops = take_teardrop_fields(properties);
        for (const auto& [boundary, field] : pad_aliases) rename(properties, boundary, field);
        Values values{{"StringNumber", std::u16string(label)}, {"Name", std::u16string(name)}, {"X", x}, {"Y", y}};
        for (const auto size : {"PadWidth_New", "PadHeight_New"})
            if (const auto dimension = take(properties, unicode::from_utf8(size))) {
                const auto value = read_field(*dimension, length);
                values.push_back({size, value == -1. ? Value{Null{}} : Value{value}});
            }
        named(std::move(properties), pad_type, values);
        const auto pad = rows_.append(pad_type, collection, "Pad", values);
        pads_.add(component, saved, {pad, net});
        if (static_cast<std::size_t>(saved) == position - 1) {
            matching_slots.push_back(pad);
            if (dimensions) dimensions->pads.back() = pad;
        }
        if (contour && contour->next_kind() == Kind::close) contour->end();
        else points(pad, contour, "PadPoints_New");
        terminals(pad, terminal);
        paste(pad, top_paste, "PadMask_TopSegments");
        paste(pad, bottom_paste, "PadMask_BotSegments");
        pad_layers(pad, hidden, "HideLayer", "HiddenPadLayers");
        pad_layers(pad, blind, "BlindLayer", "BlindPadLayers");
        thermals(pad, spokes);
        read_teardrop_fields(rows_, pad, teardrops);
    }
    input->end();
}

void FootprintRows::points(Node owner, std::optional<Reader> input, std::string_view kind, std::u16string_view row) {
    if (!input) return;
    const auto list = rows_.append("Points", owner, kind);
    while (input->next_kind() == Kind::open) {
        const auto name = *input->begin();
        if (name != row && name != u"pt") throw asc::Error(input->position(), "expected a PCB ASC point");
        const auto x = length(*input), y = length(*input);
        input->end();
        (void)rows_.append("Point", list, "pt", {{"X", x}, {"Y", y}});
    }
    input->end();
}

void FootprintRows::paste(Node owner, std::optional<Reader> input, std::string_view kind) {
    if (!input) return;
    const auto expected = input->next_kind() == Kind::atom ? std::optional{input->count()} : std::nullopt;
    const auto list = input->next_kind() == Kind::open
        ? std::optional{rows_.append("PasteSegments", owner, kind)} : std::nullopt;
    std::size_t count = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"pt");
        const auto x1 = length(*input), y1 = length(*input), x2 = length(*input), y2 = length(*input);
        input->end();
        (void)rows_.append("PasteSegment", *list, "pt", {{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}});
        ++count;
    }
    input->end();
    if (expected && *expected != count) throw asc::Error(input->position(), "PCB ASC paste segment count does not match its rows");
}

void FootprintRows::terminals(Node owner, std::optional<Reader> input) {
    if (!input) return;
    while (input->next_kind() == Kind::open) {
        input->begin(u"PadTerminal");
        auto properties = index_fields(*input);
        input->end();
        const auto shape = take(properties, u"ShapePoints");
        Values values;
        read_named_fields(rows_, properties, "PadTerminal", values);
        const auto terminal = rows_.append("PadTerminal", owner, "PadTerminal", values);
        points(terminal, shape, "ShapePoints");
    }
    input->end();
}

void PlacementInput::pad_layers(Node pad, std::optional<Reader> input, std::string_view kind, std::string_view type) {
    if (!input) return;
    const auto list = rows_.append(type, pad, kind);
    while (input->next_kind() == Kind::open) {
        input->begin(u"pt");
        const auto layer = input->strict_integer();
        input->end();
        bind_layer(rows_.append("PcbPadLayer", list, "Item"), layer, input->position());
    }
    input->end();
}

void PlacementInput::thermals(Node pad, std::optional<Reader> input) {
    if (!input) return;
    const auto list = rows_.append("PadThermals", pad, "CustomSpokes");
    while (input->next_kind() == Kind::open) {
        input->begin(u"CustomSpoke");
        auto properties = index_fields(*input);
        input->end();
        const auto layer = key(properties, u"Layer");
        Values values;
        named(std::move(properties), "PcbPadThermal", values);
        const auto row = rows_.append("PcbPadThermal", list, "CustomSpoke", values);
        if (layer >= 0) bind_layer(row, layer, input->position());
    }
    input->end();
}

void PlacementInput::read_drawings(Node pattern, std::optional<Reader> input, LocalFootprint* dimensions) {
    const auto list = rows_.append("PcbPatternDrawings", pattern, "Shapes");
    if (!input) return;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Shape");
        const auto type = input->strict_integer();
        const auto locked = input->boolean();
        const auto layer = input->strict_integer();
        for (int i = 0; i < 6; ++i) (void)length(*input);
        const auto line = input->text(), font = input->text();
        const auto vector = input->boolean();
        const auto size = length(*input), scale = length(*input), font_width = length(*input);
        const auto angle = length(*input), width = length(*input);
        const auto show = input->strict_integer();
        input->end();
        Fields properties;
        while (input->next_kind() == Kind::open) {
            auto sibling = *input;
            const auto name = *sibling.begin();
            if (name == u"Shape") break;
            index_field(properties, name, sibling);
            *input = sibling;
        }
        if (dimensions) dimensions->shapes.emplace_back();
        if (type <= 0) continue;
        auto coordinates = take(properties, u"Points"), lines = take(properties, u"TextLines");
        // The placed drawing header supplies the stroke. Some ASC files repeat it as a named field.
        if (const auto repeated_width = take(properties, u"Width")) (void)read_field(*repeated_width, length);
        rename(properties, u"Marking_Generated", u"MarkingGenerated");
        Values values{{"Type", type}, {"Locked", locked}, {"FontName", std::u16string(font)}, {"VectorFont", vector},
            {"FontSize", size}, {"FontScale", scale}, {"FontWidth", font_width}, {"UserField", show}, {"Width", width}};
        if (!properties.contains(u"Layer")) values.push_back({"Layer", layer});
        if (!properties.contains(u"TextAngle")) values.push_back({"TextAngle", angle});
        named(std::move(properties), drawing_type, values);
        const auto drawing = rows_.append(drawing_type, list, "Shape", values);
        if (dimensions) dimensions->shapes.back() = drawing;
        points(drawing, coordinates, "Points_New");
        const auto text = rows_.append("TextLines", drawing, "TextLine");
        if (lines) {
            while (lines->next_kind() == Kind::open) {
                lines->begin(u"TextLine");
                const auto value = lines->text();
                lines->end();
                (void)rows_.append("TextLine", text, "pt", {{"Text", std::u16string(value)}});
            }
            lines->end();
        } else if (type == 7 || !line.empty()) (void)rows_.append("TextLine", text, "pt", {{"Text", std::u16string(line)}});
    }
    input->end();
}

void PlacementInput::read_holes(Node pattern, std::optional<Reader> input, LocalFootprint* dimensions) {
    const auto list = rows_.append("PcbHoles", pattern, "Holes");
    if (!input) return;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Hole");
        const auto enabled = input->boolean(), locked = input->boolean();
        const auto x = length(*input), y = length(*input), diameter = length(*input), drill = length(*input);
        const auto group = input->strict_integer();
        input->end();
        std::optional<Node> hole;
        if (enabled) hole = rows_.append("Hole", list, "Hole",
            {{"Enabled", true}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", diameter}, {"HoleDiam", drill}, {"Group", group}});
        if (dimensions) dimensions->holes.push_back(hole);
    }
    input->end();
}

void PlacementInput::dimensions(Node pattern, Reader input, LocalFootprint& objects) {
    const auto list = rows_.append("PcbPatternDimensions", pattern, "Dimensions");
    std::vector<Node> discarded;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Dimension");
        auto properties = index_fields(input);
        input.end();
        const auto enabled = take(properties, u"Enabled");
        if (enabled && !read_field(*enabled, &Reader::boolean)) continue;
        const auto endpoint = [&](std::u16string_view side) {
            const std::u16string suffix(side);
            return LibraryEndpoint{key(properties, u"Connected" + suffix), key(properties, u"Object" + suffix, 0),
                key(properties, u"SubObject" + suffix, 0), key(properties, u"Point" + suffix, 0)};
        };
        const std::array ends{endpoint(u"1"), endpoint(u"2")};
        Values values{{"Enabled", true}, {"Anchor1", Null{}}, {"Anchor2", Null{}}};
        if (!properties.contains(u"FontMono")) values.push_back({"FontMono", false});
        named(std::move(properties), dimension_type, values);
        const auto dimension = rows_.append(dimension_type, list, "Dimension", values);
        if (!imported_dimensions_.bind_local(rows_, dimension, ends, objects, dimension_type, drawing_type))
            discarded.push_back(dimension);
    }
    input.end();
    if (!discarded.empty()) rows_.assembler().erase_closed_subtrees(discarded);
}

void FootprintRows::model(Node pattern, std::optional<Reader> input) {
    if (!input) return;
    auto properties = index_fields(*input);
    input->end();
    auto frame = require(properties, u"pt", input->position());
    rename(properties, u"IPC_X", u"IPC_XOff");
    rename(properties, u"IPC_Y", u"IPC_YOff");
    rename(properties, u"ModelType", u"Type");
    Values values;
    read_named_fields(rows_, properties, "Model3D", values);
    const auto model = rows_.append("Model3D", pattern, "Model3D", values);
    for (const auto [kind, type] : {std::pair{"Rotate", "ModelRotate"}, {"Offset", "ModelOffset"}, {"Zoom", "ModelZoom"}}) {
        const auto x = length(frame), y = length(frame), z = length(frame);
        (void)rows_.append(type, model, kind, {{"X", x}, {"Y", y}, {"Z", z}});
    }
    const auto mirror = frame.boolean(), no_search = frame.boolean();
    const auto units = frame.strict_integer();
    frame.end();
    rows_.update("Model3D", model, {{"Mirror", mirror}, {"NoSearch", no_search}, {"Units", units}});
}

void PlacementInput::user_fields(Node component, std::optional<Reader> input) {
    const auto list = rows_.append("PcbUserFields", component, "UserFields");
    if (!input) return;
    while (input->next_kind() == Kind::open) {
        input->begin(u"UserField");
        const auto name = input->text(), value = input->text();
        const auto type = input->strict_integer();
        auto properties = index_fields(*input);
        input->end();
        Values values{{"Name", std::u16string(name)}, {"Value", std::u16string(value)}, {"Type", type}};
        named(std::move(properties), "PcbUserField", values);
        (void)rows_.append("PcbUserField", list, "UserField", values);
    }
    input->end();
}

void PlacementInput::choices(Node pattern, std::optional<Reader> input) {
    if (!input) return;
    const auto list = rows_.append("PossibleNames", pattern, "PossibleNames");
    const auto expected = input->next_kind() == Kind::atom ? std::optional{input->count()} : std::nullopt;
    std::size_t count = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"PossibleName");
        const auto name = input->text();
        input->end();
        (void)rows_.append("PossibleName", list, "PossibleName", {{"Name", std::u16string(name)}});
        ++count;
    }
    input->end();
    if (expected && *expected != count) throw asc::Error(input->position(), "PCB ASC possible name count does not match its rows");
}

void PlacementInput::classifications(Node owner, std::string_view kind, std::optional<Reader> input) {
    if (!input) return;
    const auto list = rows_.append("Classifications", owner, kind);
    for (auto count = input->count(); count; --count) {
        const auto row = *input->begin();
        if (row != u"Component_Type" && row != u"Pattern_Type" && row != u"Type" && row != u"CategoryType")
            throw asc::Error(input->position(), "expected a PCB ASC classification");
        const auto type = input->text(), subtype = input->text();
        const auto type_id = input->strict_integer(), subtype_id = input->strict_integer();
        input->end();
        (void)rows_.append("CategoryType", list, "CategoryType", {{"Type", std::u16string(type)}, {"SubType", std::u16string(subtype)},
            {"TypeIndex", type_id}, {"SubTypeIndex", subtype_id}});
    }
    input->end();
}

void PlacementInput::internal_connections(Node component, std::span<const Node> pads, std::optional<Reader> pairs,
                                          std::optional<Reader> policies) {
    PcbInternalConnectionImport connection(rows_, component, pads);
    const auto slot = [&](std::int64_t key, std::size_t where) {
        const auto match = pad_slots_.find(key);
        if (match == pad_slots_.end()) throw asc::Error(where, "unavailable PCB ASC internal pad key");
        return match->second;
    };
    if (pairs) {
        while (pairs->next_kind() == Kind::open) {
            pairs->begin(u"pt");
            const auto first = pairs->strict_integer(), second = pairs->strict_integer();
            pairs->end();
            connection.add_pair(slot(first, pairs->position()), slot(second, pairs->position()));
        }
        pairs->end();
    }
    if (policies) {
        while (policies->next_kind() == Kind::open) {
            policies->begin(u"IntCon");
            auto fields = index_fields(*policies);
            policies->end();
            const auto connect_all = read_field(require(fields, u"ConnectAll", policies->position()), &Reader::boolean);
            auto selected = require(fields, u"PadNum", policies->position());
            auto lines = require(fields, u"Line", policies->position());
            reject_remaining(fields);
            std::vector<std::size_t> members;
            while (selected.next_kind() == Kind::open) {
                selected.begin(u"pt");
                const auto id = selected.strict_integer();
                selected.end();
                members.push_back(slot(id, selected.position()));
            }
            selected.end();
            while (lines.next_kind() == Kind::open) {
                lines.begin(u"pt");
                (void)lines.strict_integer();
                (void)lines.strict_integer();
                lines.end();
            }
            lines.end();
            if (connection.apply_policy(std::move(members), connect_all) != PcbInternalConnectionImport::PolicyResult::applied)
                ++inconsistent_policies_;
        }
        policies->end();
    }
    connection.finish();
}
} // namespace diptrace::detail::pcb_asc
