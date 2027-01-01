#include <diptrace/pattern.hpp>
#include <diptrace/pcb.hpp>

#include "pad_defaults.hpp"
#include "pcb_dip_encoder.hpp"
#include "pcb_dip_input.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_import.hpp"
#include "pcb_import_dimensions.hpp"
#include "pcb_import_frame.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_routing_priority.hpp"
#include "pcb_static_via.hpp"

#include <algorithm>

namespace diptrace::pcb {
namespace {

void normalize_placement_objects(detail::DipInput& reader, const detail::DipPreamble& head,
        std::span<const detail::DipPlacement> placements, const Diagnostics& diagnostics) {
    auto& rows = reader.rows();
    std::vector<detail::LibraryImport::Node> layers;
    std::vector<detail::LibraryImport::Node> discarded;
    for (const auto& layer : head.layers) layers.push_back(layer.layer);
    std::size_t changed = 0, reclassified = 0, initialized_settings = 0, custom_pads = 0;
    const auto via_field = rows.field("PcbComponent", "Via");
    for (const auto& placement : placements) {
        if (!placement.component || !placement.pattern || !rows.boolean("PcbComponent", *placement.component, "Enabled")) continue;
        const auto component = *placement.component, pattern = *placement.pattern;
        const auto declared = rows.integer("PcbPattern", pattern, "Type");
        const detail::pcb_placement_frame::PhysicalRows body(rows, pattern);
        const auto kind = detail::pcb_placement_kind(rows, declared, body.pads, body.drawings, body.holes);
        bool normalized = kind != declared;
        if (normalized) rows.update("PcbPattern", pattern, {{"Type", kind}});
        if (detail::pcb_standalone_hidden_markings(kind))
            normalized |= detail::hide_pcb_standalone_markings(rows, component);
        reclassified += normalized;

        bool initialized = false;
        if (kind == 15 || kind == detail::static_via_type) {
            initialized |= detail::initialize_pcb_standalone_origin(rows, pattern);
            for (const auto collection : {"HierarchyPath", "AssemblyExclude", "IntConRecords", "InternalConnections"}) {
                if (const auto owner = rows.child(component, collection)) {
                    const auto children = rows.children(*owner);
                    initialized |= !children.empty();
                    discarded.insert(discarded.end(), children.begin(), children.end());
                }
            }
        }
        if (declared == detail::static_via_type) {
            if (const auto model = rows.child(pattern, "Model3D")) {
                initialized |= detail::static_via_model_has_settings(rows, *model);
                discarded.push_back(*model);
            }
        }
        initialized_settings += initialized;
        if (kind == detail::static_via_type) {
            if (const auto style = rows.assembler().target_ordinal(component, via_field))
                changed += detail::normalize_static_via(rows, pattern, body.pads.front(), head.vias.at(*style), layers);
        } else {
            const auto bottom = rows.boolean("PcbComponent", component, "BottomSide");
            for (const auto pad : body.pads) {
                if (!rows.boolean("PcbPad", pad, "Standard") || rows.integer("PcbPad", pad, "PadShape_New") == 20) continue;
                const auto mirrored = bottom != rows.boolean("PcbPad", pad, "Sided");
                if (detail::matches_pad_defaults(rows, pattern, pad, "PcbPattern", "PcbPad", mirrored)) continue;
                rows.update("PcbPad", pad, {{"Standard", false}});
                ++custom_pads;
            }
        }
    }
    rows.assembler().erase_closed_subtrees(discarded);
    if (reclassified && diagnostics.report)
        diagnostics.report->notices.push_back({"standalone-object-normalization", "dip", "Normalized standalone placement kinds and marking visibility.",
            {}, "Current physical geometry and connectivity are retained.", Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    if (initialized_settings && diagnostics.report)
        diagnostics.report->notices.push_back({"standalone-object-data", "dip", "Initialized independent settings for standalone placements.",
            {}, "Physical geometry and pad connections are retained.", Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    if (changed && diagnostics.report)
        diagnostics.report->notices.push_back({"static-via-style", "dip", "Resolved static-via size, drill and copper span from the selected style.",
            {}, "Pad identity and independent settings are retained.", Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    if (custom_pads && diagnostics.report)
        diagnostics.report->notices.push_back({"pad-default-status", "dip", "Marked " + std::to_string(custom_pads)
            + " pads with individual geometry or mask settings as custom.", {}, "Current pad geometry and settings are retained.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
}

} // namespace

Document new_document() {
    RecordInit layers{"PcbCopperLayers", {}, {{"Layer", new_layer(u"Top")}, {"Layer", new_layer(u"Bottom")}}};
    RecordInit cache{"CacheLibrary", {}, {{"Categories", {"Categories", {}, {}}},
        {"Subfolders", {"Subfolders", {}, {}}}, {"Slots", {"Slots", {}, {}}}}};
    RecordInit board{"Board", {{"CompRotate", true}}, {{"Layers", std::move(layers)}, {"ViaStyles", {"PcbViaStyles", {}, {}}},
        {"NetClasses", {"PcbNetClasses", {}, {}}}, {"Components", {"PcbComponents", {}, {}}},
        {"Nets", {"PcbNets", {}, {}}}, {"DesignCache_Links", {"DesignCacheLinks", {}, {}}},
        {"CacheLib", std::move(cache)}}};
    return Document{schema(), {"PcbDocument", {{"Units", u"mm"}, {"Scale", 100.}, {"Xpos", 0.}, {"Ypos", 0.}},
        {{"Board", std::move(board)}}}};
}

RecordInit new_component(std::u16string name, std::u16string reference) {
    auto footprint = detail::pcb_import_prototype("PcbPattern");
    footprint.values.push_back({"Width", 0.});
    footprint.values.push_back({"Height", 0.});
    footprint.children = {{"Pads", {"PcbPads", {}, {}}}, {"Shapes", {"PcbPatternDrawings", {}, {}}},
        {"Holes", {"PcbHoles", {}, {}}}, {"Dimensions", {"PcbPatternDimensions", {}, {}}},
        {"Pattern_CategoryTypes", {"Classifications", {}, {}}},
        {"Model3D", detail::pcb_import_prototype("Model3D")}};
    return {"PcbComponent", {{"Name", std::move(name)}, {"RefDes", std::move(reference)}, {"HiddenId", std::int64_t{-1}},
        {"Enabled", true}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.}, {"ShowFiducial", std::int64_t{0}}}, {{"Pattern", std::move(footprint)},
        {"UserFields", {"PcbUserFields", {}, {}}}, {"Component_CategoryTypes", {"Classifications", {}, {}}}}};
}

RecordInit new_pad(std::u16string number, std::u16string name, double x, double y) {
    auto pad = pattern::new_pad(std::move(number), std::move(name), x, y);
    pad.type = "PcbPad";
    detail::omit_empty_pcb_paste_segments(pad);
    pad.values.push_back({"Group", std::int64_t{-1}});
    pad.values.push_back({"SignalDelay", 0.});
    return pad;
}

RecordInit new_user_field(std::u16string name, std::u16string value, std::int64_t kind) {
    return {"PcbUserField", {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", kind}}, {}};
}

RecordInit new_pattern_drawing(std::int64_t kind) {
    auto drawing = pattern::new_drawing(7);
    drawing.type = "PcbPatternDrawing";
    const auto type = std::ranges::find(drawing.values, "Type", &NamedValue::name);
    if (type == drawing.values.end()) throw std::logic_error("the shared drawing draft has no Type");
    type->value = kind;
    std::erase_if(drawing.values, [](const auto& value) { return value.name == "TextShow"; });
    drawing.values.push_back({"Width", .3});
    drawing.values.push_back({"Group", std::int64_t{-1}});
    return drawing;
}

RecordInit new_net(std::u16string name) {
    return {"PcbNet", {{"Name", std::move(name)}, {"Enabled", true}, {"Highlighted", false}, {"MeanderGap", -1.}},
        {{"Pads", {"PcbNetMembers", {}, {}}}, {"Traces", {"PcbTraces", {}, {}}}}};
}

RecordInit new_trace() { return {"PcbTrace", {}, {{"Points", {"PcbTracePoints", {}, {}}}}}; }

RecordInit new_point(double x, double y, double width) {
    return {"PcbTracePoint", {{"X", x}, {"Y", y}, {"Width", width}}, {}};
}

RecordInit new_layer(std::u16string name) { return {"PcbCopperLayer", {{"Name", std::move(name)}, {"Enabled", true}}, {}}; }

RecordInit new_via_style(std::u16string name, double size, double hole_size) {
    return {"PcbViaStyle", {{"Name", std::move(name)}, {"Size", size}, {"HoleSize", hole_size}}, {}};
}

RecordInit new_net_class(std::u16string name) { return {"PcbNetClass", {{"Name", std::move(name)}}, {}}; }

RecordInit new_removed_pair(std::u16string name) {
    return {"PcbRemovedDifferentialPair", {{"Name", std::move(name)}},
        {{"PadPoints", {"PcbPairedPads", {}, {}}}, {"Segments", {"PcbPairSegments", {}, {}}}}};
}

RecordInit new_pair(std::u16string name) {
    auto pair = new_removed_pair(std::move(name));
    pair.type = "PcbDifferentialPair";
    pair.children.push_back({"PosSeparateTraces", {"PcbPositiveTraces", {}, {}}});
    pair.children.push_back({"NegSeparateTraces", {"PcbNegativeTraces", {}, {}}});
    return pair;
}

Document read_dip(std::span<const std::uint8_t> input, const DipInputContext& context) {
    const auto& diagnostics = context.diagnostics;
    try {
        detail::DipInput reader(input);
        const auto head = reader.preamble();
        if (reader.version() >= detail::dip_minimum_priority_revision)
            for (const auto& entry : head.classes)
                detail::normalize_pcb_routing_priority(reader.rows(), entry.net_class, diagnostics, "dip");
        auto placed = reader.placements(head, diagnostics);
        auto nets = reader.electrical(head, placed);
        auto layout = reader.board_layout(head, placed, nets);
        const auto pours = reader.copper_pours(head, layout, nets);
        auto dimensions = reader.board_dimensions(head);
        const auto settings = reader.settings(head, layout, context.fallback_units);
        reader.placement_metadata(placed, pours);
        const auto cache = reader.begin_cache(head, diagnostics);
        auto definitions = reader.cache_definitions(cache, diagnostics);
        auto routing = reader.initial_pairs(head, settings, nets);
        reader.routing_extensions(head, routing, nets, placed);
        reader.fractional_viewport(head);
        reader.layer_stack(head, settings, placed);
        const auto lengths = reader.length_rules(head, layout, placed, nets, diagnostics);
        reader.meanders(nets, routing);
        reader.mask_extensions(settings, routing, placed, definitions);
        reader.grid_and_clearance(settings, placed);
        reader.global_markings(head);
        for (const auto& slot : placed) {
            reader.placed_geometry(slot);
            reader.placed_internal_connections(slot);
        }
        reader.board_drawing_extensions(layout);
        reader.cached_geometry(definitions, diagnostics);
        reader.display_extensions(head, settings, routing, diagnostics);
        reader.cached_pin_rotations(definitions);
        reader.teardrops(head, placed, nets, diagnostics);
        reader.project_extensions(head, layout, placed, definitions, diagnostics);
        reader.suppliers(layout, placed, definitions);
        reader.resource_paths(head, layout, placed, cache, diagnostics);
        reader.column_titles(layout);
        reader.recent_extensions(head, layout, placed, nets, routing, pours, dimensions, definitions);
        reader.require_end();

        detail::PcbDimensionImport dimension_import;
        const bool reconstruct_cache = reader.version() < 39;
        if (reconstruct_cache) {
            // These definitions come from the saved physical frame. Bind the
            // footprint-local references before making the independent copies.
            reader.bind_footprint_dimensions(placed, definitions, dimension_import);
            reader.modernize_legacy_cache(head, cache, placed, diagnostics);
            // Disabled records belong to the reconstructed template only.
            auto& rows = reader.rows();
            std::vector<detail::LibraryImport::Node> inactive;
            for (auto& placement : placed) for (auto& saved : placement.dimensions) {
                if (!saved.dimension || rows.boolean("PcbPatternDimension", *saved.dimension, "Enabled")) continue;
                inactive.push_back(*saved.dimension);
                saved.dimension.reset();
            }
            rows.assembler().erase_closed_subtrees(inactive);
        }
        if (reader.version() < 47) {
            static const text::Layout default_layout;
            reader.modernize_legacy_markings(head, placed, context.text_layout ? *context.text_layout : default_layout, diagnostics);
            reader.rebase_legacy_placements(placed, diagnostics);
        }
        reader.normalize_traces(nets, routing, diagnostics);
        reader.bind_differential_routes(head, placed, nets, routing, diagnostics);
        reader.bind_trace_endpoints(placed, nets, routing, diagnostics);
        if (!reconstruct_cache) reader.bind_footprint_dimensions(placed, definitions, dimension_import);
        reader.bind_board_dimensions(head, layout, placed, nets, pours, dimensions, dimension_import);
        dimension_import.report(diagnostics, "dip");
        reader.bind_design_checks(head, layout, placed, nets, pours, routing, lengths, settings, diagnostics);
        reader.bind_route_groups(layout, nets, routing);
        normalize_placement_objects(reader, head, placed, diagnostics);
        reader.modernize_thermal_spokes(head, placed, nets, pours, diagnostics);
        reader.normalize_secondary_footprints(cache);
        const auto automatic_refdes = detail::complete_pcb_markings(reader.rows(), head.board, "dip", diagnostics);
        if (const auto count = reader.empty_geometric_lines(); count && diagnostics.report) {
            diagnostics.report->notices.push_back({"pcb-geometric-empty-line", "dip", "Omitted " + std::to_string(count)
                + " empty PCB drawing compatibility lines.", {}, "Drawing geometry remains.", Severity::info,
                Operation::import_, diagnostics.file, diagnostics.label});
        }
        if (const auto count = reader.inactive_drawing_strokes(); count && diagnostics.report) {
            diagnostics.report->notices.push_back({"pcb-filled-drawing-stroke", "dip", "Cleared unused stroke widths on "
                + std::to_string(count) + " filled board drawings.", {}, "Drawing geometry remains.", Severity::info,
                Operation::import_, diagnostics.file, diagnostics.label});
        }
        auto document = reader.rows().finish();
        detail::rebuild_pcb_automatic_refdes(document, automatic_refdes, diagnostics, reader.version(), context.text_layout.get());
        if (diagnostics.report) {
            const auto modeled = document.root().child("Board").child("Nets").children("Net");
            std::size_t active = 0;
            for (const auto& net : nets)
                if (net.net) detail::report_pcb_net_routing_copy(diagnostics, "dip", modeled.at(active++), net.routing_copy);
        }
        return document;
    } catch (const std::exception& error) {
        if (diagnostics.report) diagnostics.report->notices.push_back({"import-failed", "dip", error.what(), {},
            "The DIP could not be loaded.", Severity::error, Operation::import_, diagnostics.file, diagnostics.label});
        throw;
    }
}

std::span<const int> dip_write_versions() noexcept { return detail::dip_output_versions; }
int dip_default_write_version() noexcept { return detail::dip_default_output_version; }

static std::vector<std::uint8_t> encode_dip(const Document& document, const DipOutputContext& context, std::ostream* stream) {
    try {
        detail::DipEncoder output(document, context, stream);
        output.prefix();
        output.placed_components();
        output.electrical();
        output.base_board();
        output.settings();
        output.placement_metadata();
        output.library_cache();
        output.initial_pairs();
        output.routing_extensions();
        output.fractional_viewport();
        output.layer_stack();
        output.length_rules();
        output.meanders();
        output.mask_settings();
        output.placed_masks();
        output.cache_masks();
        output.grid_settings();
        output.global_markings();
        output.placed_extensions();
        output.board_drawing_extensions();
        output.cache_geometry();
        output.display_extensions();
        output.cache_pin_rotations();
        output.teardrops();
        output.project_extensions();
        output.suppliers();
        output.resource_paths();
        output.column_titles();
        output.recent_extensions();
        return std::move(output).finish();
    } catch (const std::exception& error) {
        const auto& diagnostics = context.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"export-failed", "dip", error.what(), {},
            "Output was not produced.", Severity::error, Operation::export_, diagnostics.file, diagnostics.label});
        throw;
    }
}

std::vector<std::uint8_t> write_dip(const Document& document, const DipOutputContext& context) {
    return encode_dip(document, context, nullptr);
}

void write_dip_to(std::ostream& stream, const Document& document, const DipOutputContext& context) {
    (void)encode_dip(document, context, &stream);
}

} // namespace diptrace::pcb
