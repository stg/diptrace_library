#include "pcb_xml_input.hpp"
#include "pcb_xml_library.hpp"
#include "pcb_markings.hpp"
#include "pcb_import_frame.hpp"
#include "pcb_import_placement.hpp"
#include "pad_defaults.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/unicode.hpp>

namespace diptrace::detail {
namespace {
using namespace pcb_placement_frame;
using geometry::Point;

void copy_placement_groups(LibraryImport& rows, Node source, const PhysicalRows& placed) {
    const auto groups = rows.child(source, "Pattern_Groups");
    if (!groups || rows.children(*groups, "pt").empty()) return;
    const PhysicalRows definition(rows, source);
    // A placed object carries membership by local number. Its template can
    // still own the group record and its independent position.
    const auto copy = [&](std::span<const Node> before, std::span<const Node> after,
                          std::string_view from, std::string_view to) {
        const auto group = rows.field(from, "Group");
        for (std::size_t i = 0; i < before.size(); ++i)
            if (const auto selection = rows.assembler().target_ordinal(before[i], group))
                rows.update(to, after[i], {{"Group", static_cast<std::int64_t>(*selection)}});
    };
    copy(definition.pads, placed.pads, "LibraryPad", pad_type);
    copy(definition.drawings, placed.drawings, "LibraryPatternDrawing", drawing_type);
    copy(definition.holes, placed.holes, "LibraryHole", "Hole");
    copy(definition.dimensions, placed.dimensions, "LibraryDimension", dimension_type);
}

} // namespace

bool PcbXmlInput::placement_record(Frame& row, const Frame& parent) {
    auto& f = row.fields;
    switch (row.tag) {
    case Tag::component: {
        constexpr std::string_view sides[]{"Top", "Bottom"}, alignment[]{"Pad", "Origin"}, show[]{"Common", "Show", "Hide"};
        auto& placement = placements_.back();
        const auto key = f.required("Id").integer();
        if (key < 0 || !component_keys_.emplace(key, placements_.size() - 1).second)
            throw xml::Error(row.position, "invalid or duplicate PCB XML component Id");
        placement.style = f.text("PatternStyle", u"");
        placement.group = f.integer("Group", -1);
        if (const auto via = f.take("ViaStyle")) placement.via = via->integer();
        if (const auto kind = f.take("Type")) placement.type = xml_pcb_pattern_type(*kind);
        constexpr std::string_view common[]{"Show", "Hide"}, courtyard[]{"Show", "Hide", "Show if not center"};
        if (const auto origin = f.take("OriginCommon")) placement.origin_common = origin->choice(common);
        if (const auto origin = f.take("OriginCourtyard")) placement.origin_courtyard = origin->choice(courtyard);
        const auto side = f.take("Side"), align = f.take("GridAlign"), fiducial = f.take("ShowFiducials");
        const auto side_number = side ? side->choice(sides) : 0;
        if (side_number < 0 || side_number > 1) throw xml::Error(row.position, "unknown PCB placement side");
        const auto [x, y] = point(f, "X", "Y");
        const auto legacy_size = f.number("MarkingFontSize", 5.);
        const auto clearance = f.take("PlacementClearance");
        rows_.update(component_type, row.node, {{"Name", f.text("Name", u"")}, {"RefDes", f.text("RefDes", u"")},
            {"X", x}, {"Y", y}, {"Angle", f.number("Angle", 0.)}, {"HiddenId", f.integer("UpdateId", -1)},
            {"BottomSide", side_number == 1}, {"Flipped", f.boolean("Flip", false)}, {"HorizontalFlip", f.boolean("HorzFlip", false)},
            {"Selected", f.boolean("Selected", false)}, {"Locked", f.boolean("Locked", false)}, {"PanelExclude", f.boolean("PanelExclude", false)},
            {"MarkingFontSize", f.number("MarkingFontSizeFloat", legacy_size)}, {"GsType", align ? align->choice(alignment) : (current_xml_fields_ ? 1 : 0)},
            {"ShowFiducial", fiducial ? fiducial->choice(show) : 0}, {"ShieldGroup", f.integer("ShieldGroup", -1)},
            {"PlacementClearance", clearance ? units_.to_shared(clearance->number()) : -1.}});
        fields(row, row.node, component_type, Measure::text, {"Value", "Manufacturer", "Datasheet"});
        fields(row, row.node, component_type, Measure::boolean, {"CustomMarkingFont", "MarkingFontAll"});
        break;
    }
    case Tag::component_path: {
        const auto path = f.text("Path", u"");
        rows_.update(component_type, row.node, {{"LibPath", path}, {"LibPath_Variable", f.text("Var", path)}});
        break;
    }
    case Tag::component_category:
        rows_.update(component_type, row.node, {{"Component_CategoryName", f.text("Name", u"")},
            {"Component_CategoryIndex", f.integer("Index", -1)}});
        break;
    case Tag::component_classification:
        if (!f.has("Type")) throw xml::Error(row.position, "PCB XML component classification requires a Type element");
        break;
    case Tag::classification_name:
        rows_.update("CategoryType", row.node, {{row.name, unicode::from_utf8(row.content)}, {row.name + "Index", f.integer("Index", -1)}});
        break;
    case Tag::component_pad: {
        const auto explicit_style = f.take("DefStyle");
        (void)f.integer("InternalConnection", -1); // Pad group numbers are derived from the current connections.
        auto& pad = placements_.back().overrides.back();
        pad.key = f.integer("Id", -1);
        pad.net = f.integer("NetId", -1);
        pad.shield = f.integer("ShieldGroup", -1);
        pad.delay = f.number("SignalDelay", 0.);
        if (explicit_style) pad.standard = explicit_style->boolean();
        if (const auto note = f.take("Note")) pad.note = note->text();
        pad.position = row.position;
        break;
    }
    case Tag::component_user: {
        constexpr std::string_view types[]{"Text", "Link"};
        const auto type = f.take("Type");
        rows_.update("PcbUserField", row.node, {{"Name", f.text("Name", u"")}, {"Value", f.text("Text", u"")},
            {"Type", type ? type->choice(types) : 0}});
        break;
    }
    case Tag::marking_side: {
        constexpr std::string_view shows[]{"Common", "Show", "Hide"}, horz[]{"Center", "Right", "Left"}, vert[]{"Center", "Bottom", "Top"};
        constexpr std::string_view aligns[]{"Common", "Center", "Top", "Bottom", "Left", "Right", "Corner", "Auto", "Position"};
        const bool user = parent.tag == Tag::component_user;
        const auto label = std::string_view(parent.name).substr(0, user ? 0 : parent.name.size() - std::string_view("Marking").size());
        const auto prefix = pcb_marking_prefix(label, user ? "" : "_", row.name);
        const auto show = f.take("Show"), align = f.take("Align"), h = f.take("Horz"), v = f.take("Vert");
        const auto [x, y] = point(f, "X", "Y");
        rows_.update(user ? "PcbUserField" : component_type, row.node,
            {{prefix+"Show", show ? show->choice(shows) : 0}, {prefix+"Align", align ? align->choice(aligns) : 0},
             {prefix+"Horz", h ? h->choice(horz, "Left") : 0}, {prefix+"Vert", v ? v->choice(vert, "Top") : 0},
             {prefix+"X", x}, {prefix+"Y", y}, {prefix+"Angle", f.number("Angle", 0.)}});
        break;
    }
    case Tag::components: case Tag::component_pads: case Tag::component_marking: case Tag::component_users: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::apply_placement_pad(SavedPad& saved, const PlacementPad& input) {
    saved.net = input.net;
    saved.position = input.position;
    const auto pad = saved.pad;
    rows_.update(pad_type, pad, {{"SignalDelay", input.delay}, {"ShieldGroup", input.shield}});
    if (input.standard) rows_.update(pad_type, pad, {{"Standard", *input.standard}});
    if (input.note) rows_.update(pad_type, pad, {{"Name", *input.note}});
    if (input.options) apply_pad_options(pad, *input.options);
}

bool PcbXmlInput::finish_static_via(PlacementInput& placement, Node pattern, std::optional<Node> style,
        std::span<const Node> layers, bool common_fiducials) {
    const auto list = rows_.child(pattern, "Pads");
    const auto pads = list ? *list : rows_.append("PcbPads", pattern, "Pads");
    const auto previous = rows_.children(pads, "Pad");
    if (previous.size() > placement.overrides.size())
        rows_.assembler().erase_closed_subtrees(std::span{previous}.subspan(placement.overrides.size()));
    for (std::size_t ordinal = 0; ordinal < placement.overrides.size(); ++ordinal) {
        const auto& input = placement.overrides[ordinal];
        const auto reused = ordinal < previous.size();
        const auto pad = reused ? previous[ordinal] : rows_.append(pad_type, pads, "Pad");
        if (reused) {
            rows_.assembler().erase_closed_subtrees(rows_.children(pad));
            rows_.assembler().remove_optional(pad, rows_.field(pad_type, "Id"));
            rows_.update(pad_type, pad, pcb_import_prototype(pad_type).values);
        }
        const auto label = std::to_string(ordinal + 1);
        rows_.update(pad_type, pad, {{"StringNumber", std::u16string(label.begin(), label.end())}, {"PadWidth_New", Null{}},
            {"PadHeight_New", Null{}}, {"PadHole", .5}, {"PadHoleH", .5}});
        if (input.key >= 0 && !placement.pads.emplace(input.key, pads_.size()).second)
            throw xml::Error(input.position, "duplicate PCB XML placed via pad key");
        apply_placement_pad(pads_.emplace_back(SavedPad{pad, -1, input.position}), input);
    }
    const PhysicalRows body(rows_, pattern);
    const auto kind = pcb_placement_kind(rows_, static_via_type, body.pads, body.drawings, body.holes);
    rows_.update(pattern_type, pattern, {{"Type", kind}, {"OriginX", 0.}, {"OriginY", 0.}});
    if (rows_.boolean(component_type, placement.node, "BottomSide")) transform_footprint(rows_, pattern, body, {}, true, false);
    if (kind == static_via_type && style) return normalize_static_via(rows_, pattern, body.pads.front(), *style, layers);
    const auto show = rows_.integer(component_type, placement.node, "ShowFiducial");
    const auto bounds = footprint_bounds(rows_, body, kind, show == 1 || (show == 0 && common_fiducials));
    size_pattern(rows_, pattern, bounds);
    if (bounds) rebase_placement(rows_, placement.node, pattern, body, bounds->center(),
        kind != 15 && kind != static_via_type, rows_.boolean("Board", board(), "CompRotate"));
    return false;
}

void PcbXmlInput::finish_placements(std::span<const Node> layers) {
    if (placements_.empty()) return;
    auto& assembly = rows_.assembler();
    auto placed_drawing = assembly.copy_type("LibraryPatternDrawing", drawing_type, {{"Group", std::int64_t{-1}}});
    placed_drawing.fields.emplace_back(rows_.field("LibraryPatternDrawing", "TextShow"), rows_.field(drawing_type, "UserField"));
    const std::array types{
        assembly.copy_type("Pattern", pattern_type, {}, {"Pattern_Groups", "UserFields", "InternalConnections"}),
        assembly.copy_type("LibraryPads", "PcbPads"), assembly.copy_type("LibraryPad", pad_type, {{"Group", std::int64_t{-1}}}),
        assembly.copy_type("LibraryPatternDrawings", "PcbPatternDrawings"),
        std::move(placed_drawing),
        assembly.copy_type("LibraryHoles", "PcbHoles"), assembly.copy_type("LibraryHole", "Hole", {{"Group", std::int64_t{-1}}}),
        assembly.copy_type("LibraryDimensions", "PcbPatternDimensions"),
        assembly.copy_type("LibraryDimension", dimension_type, {{"Group", std::int64_t{-1}}}),
    };
    const auto settings = rows_.child(board(), "Settings");
    const auto via_styles = rows_.children(*rows_.child(board(), "ViaStyles"), "ViaStyle");
    const bool common_fiducials = !settings || !present(rows_, *settings, "PcbSettings", "ShowCompFiducials")
        || rows_.boolean("PcbSettings", *settings, "ShowCompFiducials");
    std::size_t corrected_defaults = 0, static_vias = 0, refreshed_vias = 0, initialized_origins = 0, cleared_models = 0;
    bool normalized_objects = false;
    std::vector<Node> unused_models;
    for (auto& placement : placements_) {
        placement.pad_begin = pads_.size();
        const auto node = placement.node;
        std::optional<Node> style, source;
        if (placement.via && *placement.via >= 0) {
            const auto selected = via_keys_.find(*placement.via);
            if (selected == via_keys_.end()) throw xml::Error(placement.position, "unavailable PCB XML placement via style");
            style = selected->second;
            rows_.resolve(node, "Via", *style);
        }
        if (!placement.style.empty() && library_) {
            const auto footprint = library_->placement_template(placement.style, placement.position, placement.type);
            source = footprint.node;
            placement.members = footprint.members;
        }
        const bool implicit_via = placement.style.empty() && style && placement.type == static_via_type;
        if (!source && !implicit_via) throw xml::Error(placement.position, "PCB XML placement requires a footprint style");
        const auto pattern = [&] {
            if (source) return assembly.copy_subtree(*source, node, "Pattern", types);
            const std::array defaults{NamedValue{"Type", static_via_type}, NamedValue{"Mounting", std::int64_t{0}},
                NamedValue{"Width", .001}, NamedValue{"Height", .001}};
            return rows_.append(pattern_type, node, "Pattern", defaults);
        }();
        if (placement.origin_common) rows_.update(pattern_type, pattern, {{"OriginCommon", *placement.origin_common}});
        if (placement.origin_courtyard) rows_.update(pattern_type, pattern, {{"OriginCourtyard", *placement.origin_courtyard}});
        rows_.update(component_type, node, {{"BaseName", rows_.get(pattern_type, pattern, "Name")}});
        for (const auto field : {"Value", "Manufacturer", "Datasheet"}) if (!present(rows_, node, component_type, field)) {
            const auto inherited = field == std::string_view("Manufacturer") ? "Pattern_Manufacturer" : field;
            const auto value = source && present(rows_, *source, "Pattern", inherited)
                ? rows_.get("Pattern", *source, inherited) : Value{u""};
            rows_.update(component_type, node, {{field, value}});
        }
        if (!rows_.child(node, "UserFields")) (void)rows_.append("PcbUserFields", node, "UserFields");
        if (placement.group >= 0) resolved({node, placement.group, placement.position}, group_keys_, "Group", "placement group");

        const PhysicalRows body(rows_, pattern);
        if (source) copy_placement_groups(rows_, *source, body);
        const auto template_type = rows_.integer(pattern_type, pattern, "Type");
        const auto declared = placement.type.value_or(template_type);
        if (declared == static_via_type) {
            if (const auto model = rows_.child(pattern, "Model3D")) {
                cleared_models += static_via_model_has_settings(rows_, *model);
                unused_models.push_back(*model);
            }
            if (source) {
                const auto bounds = footprint_bounds(rows_, body, template_type, common_fiducials);
                if (bounds) transform_footprint(rows_, pattern, body, bounds->center(), false, false);
            }
            rows_.update(pattern_type, pattern, {{"Type", static_via_type}});
            ++static_vias;
            refreshed_vias += finish_static_via(placement, pattern, style, layers, common_fiducials);
            const auto kind = rows_.integer(pattern_type, pattern, "Type");
            normalized_objects |= kind != declared;
            if (pcb_standalone_hidden_markings(kind))
                normalized_objects |= hide_pcb_standalone_markings(rows_, node);
            placement.pad_end = pads_.size();
            continue;
        }
        if (!placement.via && !via_styles.empty()) rows_.resolve(node, "Via", via_styles.front());
        for (const auto pad : body.pads) {
            placement.pads.emplace(rows_.integer(pad_type, pad, "Id"), pads_.size());
            pads_.push_back({pad, -1, placement.position});
        }
        placement.pad_end = pads_.size();
        std::unordered_map<std::int64_t, bool> infer_standard;
        for (const auto& override : placement.overrides) {
            const auto pad = placement.pads.find(override.key);
            if (pad == placement.pads.end() || !infer_standard.emplace(override.key, !override.standard.has_value()).second)
                throw xml::Error(override.position, "unavailable or duplicate PCB XML placement pad key");
            apply_placement_pad(pads_[pad->second], override);
        }
        const auto bounds = footprint_bounds(rows_, body, template_type, common_fiducials);
        size_pattern(rows_, pattern, bounds);
        const auto kind = pcb_placement_kind(rows_, declared, body.pads, body.drawings, body.holes);
        normalized_objects |= kind != declared;
        if (kind != template_type) rows_.update(pattern_type, pattern, {{"Type", kind}});
        const bool bottom = rows_.boolean(component_type, node, "BottomSide");
        transform_footprint(rows_, pattern, body, bounds ? bounds->center() : Point{}, bottom, template_type != 15 && template_type != 16);
        const auto show = rows_.integer(component_type, node, "ShowFiducial");
        const bool include_fiducials = kind == 20 || show == 1 || (show == 0 && common_fiducials);
        if (include_fiducials != (template_type == 20 || common_fiducials)) {
            const auto final_bounds = footprint_bounds(rows_, body, kind, include_fiducials);
            size_pattern(rows_, pattern, final_bounds);
            if (final_bounds) rebase_placement(rows_, node, pattern, body, final_bounds->center(),
                kind != 15 && kind != static_via_type, rows_.boolean("Board", board(), "CompRotate"));
        }
        if (kind == 15 || declared == 15)
            initialized_origins += initialize_pcb_standalone_origin(rows_, pattern);
        if (pcb_standalone_hidden_markings(kind))
            normalized_objects |= hide_pcb_standalone_markings(rows_, node);
        for (const auto pad : body.pads) {
            if (rows_.integer(pad_type, pad, "PadShape_New") == 20) continue;
            const auto decision = infer_standard.find(rows_.integer(pad_type, pad, "Id"));
            const bool infer = decision != infer_standard.end() && decision->second;
            const bool standard = rows_.boolean(pad_type, pad, "Standard");
            if (!standard && !infer) continue;
            const bool mirrored = bottom != rows_.boolean(pad_type, pad, "Sided");
            const bool matches = matches_pad_defaults(rows_, pattern, pad, pattern_type, pad_type, mirrored);
            if (standard != matches) rows_.update(pad_type, pad, {{"Standard", matches}});
            if (!infer && standard && !matches) ++corrected_defaults;
        }
    }
    assembly.erase_closed_subtrees(unused_models);
    if (auto* report = diagnostics_.report) {
        if (static_vias) report->notices.push_back({"xml-via-pad-initialization", "dipxml", "Built static via pads from their placement entries.",
            {}, "Pad options and connections are retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (normalized_objects) report->notices.push_back({"standalone-object-normalization", "dipxml", "Normalized standalone placement kinds and marking visibility.",
            {}, "Current physical geometry and connectivity are retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (cleared_models || initialized_origins) report->notices.push_back({"standalone-object-data", "dipxml", "Initialized independent settings for standalone placements.",
            {}, "Physical geometry and pad connections are retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (refreshed_vias) report->notices.push_back({"static-via-style", "dipxml", "Resolved via copper size, drill and span from their styles.",
            {}, "Pad identities and independent settings are retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
    if (corrected_defaults && diagnostics_.report)
        diagnostics_.report->notices.push_back({"pad-default-status", "dipxml",
            "Marked " + std::to_string(corrected_defaults) + " pads with individual geometry or mask settings as custom.",
            {}, "Current pad geometry and settings are retained.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
}

} // namespace diptrace::detail
