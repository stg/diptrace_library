#include "pcb_import_placement.hpp"
#include "pcb_import_frame.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/detail/library_output.hpp>
#include <diptrace/validation.hpp>

#include <algorithm>
#include <unordered_set>

namespace diptrace::detail {

void omit_empty_pcb_paste_segments(RecordInit& draft) {
    std::erase_if(draft.children, [](const auto& child) {
        return child.record.type == "PasteSegments" && child.record.children.empty();
    });
}

namespace {

struct BoundMarking {
    Record owner;
    std::string_view field;
};

std::optional<BoundMarking> placed_marking_binding(const ValidationView& view, const Record& drawing) {
    if (drawing.type() != "PcbPatternDrawing" || view.integer(drawing, "Type") != 7) return {};
    const auto shapes = view.parent(drawing);
    const auto pattern = shapes ? view.parent(*shapes) : std::nullopt;
    const auto component = pattern ? view.parent(*pattern) : std::nullopt;
    if (!component || component->type() != "PcbComponent" || !view.boolean(*component, "Enabled")) return {};
    const auto property = pcb_bound_marking_property(view.integer(drawing, "TextShow"));
    if (!property.name.empty()) return BoundMarking{property.footprint ? *pattern : *component, property.name};
    const auto user = view.get(drawing, "UserField");
    if (const auto* field = std::get_if<Record>(&user)) return BoundMarking{*field, "Value"};
    return {};
}

std::optional<Value> placed_marking_text(const ValidationView& view, const Record& line) {
    const auto lines = view.parent(line);
    const auto drawing = lines ? view.parent(*lines) : std::nullopt;
    if (!drawing) return {};
    const auto binding = placed_marking_binding(view, *drawing);
    if (!binding) return {};
    const auto value = view.get(binding->owner, binding->field);
    return std::holds_alternative<std::u16string>(value) ? value : Value{u""};
}

void validate_placed_marking_lines(const ValidationView& view, const Record& lines) {
    const auto drawing = view.parent(lines);
    if (drawing && placed_marking_binding(view, *drawing) && view.children(lines, "pt").size() > 1)
        throw ReferenceError("a bound PCB marking uses one line; remove extra literal lines before binding");
}

struct MarkingCompletion {
    std::size_t texts = 0, explicit_positions = 0;
    std::optional<PcbAutomaticRefdes> automatic;
};

void rebuild_refdes_positions(LibraryImport& rows, LibraryImport::Node board, LibraryImport::Node component,
        LibraryImport::Node pattern, std::span<const LibraryImport::Node> drawings,
        bool show_fiducials, MarkingCompletion& result, std::vector<std::string>* fixed_paths) {
    using namespace pcb_placement_frame;
    const auto captions = pcb_unique_refdes_drawings(drawings, [&](auto shape, std::string_view field) {
        return rows.integer(drawing_type, shape, field == "TextShow" ? "UserField" : field);
    });
    const auto choice = [&](LibraryImport::Node node, std::string_view type, std::string_view field, std::int64_t fallback) {
        return present(rows, node, type, field) ? rows.integer(type, node, field) : fallback;
    };
    const bool rotates = present(rows, board, "Board", "CompRotate")
        ? rows.boolean("Board", board, "CompRotate") : pcb_default_rotate_markings;
    const auto marking_axes = pcb_marking_axes_angle(rotates, rows.number(component_type, component, "Angle"));
    std::optional<geometry::Bounds> bounds, marking_bounds;
    for (std::size_t side = 0; side < captions.size(); ++side) {
        if (!captions[side]) continue;
        const auto caption = drawings[*captions[side]];
        if (!present(rows, caption, drawing_type, "MarkingGenerated") || !rows.boolean(drawing_type, caption, "MarkingGenerated")) continue;
        const auto prefix = pcb_marking_prefix("RefDes", "_", pcb_marking_sides[side]);
        const auto global = pcb_marking_prefix("RefDes", "_Global_", pcb_marking_sides[side]);
        const auto local_edge = choice(component, component_type, prefix + "Align", 0);
        const auto edge = local_edge ? local_edge : choice(board, "Board", global + "Align", 7);
        const bool explicit_position = local_edge == 8;
        if (!explicit_position && (edge < 1 || edge > 7)) continue;
        auto show = choice(component, component_type, prefix + "Show", 0);
        if (!show) show = choice(board, "Board", global + "Show", side == 0 ? 1 : 2);
        if (show != 1) continue;
        const auto lines = children(rows, caption, "TextLine", "pt");
        const auto points = children(rows, caption, "Points_New", "pt");
        if (lines.size() != 1 || points.size() != 1 ||
                rows.get("TextLine", lines.front(), "Text") != rows.get(component_type, component, "RefDes")) continue;
        geometry::Point position;
        if (explicit_position) {
            if (!present(rows, component, component_type, prefix + "X") ||
                    !present(rows, component, component_type, prefix + "Y")) continue;
            position = {rows.number(component_type, component, prefix + "X"),
                        rows.number(component_type, component, prefix + "Y")};
            if (marking_axes != 0.) position = geometry::transform(position, {}, -marking_axes);
        } else {
            if (!bounds) {
                const auto visibility = choice(component, component_type, "ShowFiducial", 0);
                const PhysicalRows physical(rows, pattern);
                const auto kind = rows.integer(pattern_type, pattern, "Type");
                const auto show = visibility == 1 || (visibility == 0 && show_fiducials);
                bounds = footprint_bounds(rows, physical, kind, show);
                marking_bounds = rotates ? bounds : footprint_bounds(rows, physical, kind, show, marking_axes);
            }
            if (!bounds || !marking_bounds) continue;
            const auto center = bounds->center();
            const geometry::Point size{marking_bounds->width(), marking_bounds->height()};
            if (edge == 7) {
                if (!result.automatic) result.automatic = PcbAutomaticRefdes{
                    .component = 0, .dimensions = size, .center = center, .axes_angle = marking_axes, .drawings = {}};
                result.automatic->drawings[side] = captions[side];
                continue;
            }
            const auto mirrored = present(rows, component, component_type, "BottomSide") &&
                rows.boolean(component_type, component, "BottomSide");
            const auto anchor = pcb_fixed_caption_anchor(edge, size, geometry::transform(center, {}, marking_axes), mirrored);
            position = pcb_local_caption(*anchor, marking_axes).position;
        }
        const auto point = points.front();
        if (xy(rows, point, "Point") == position) continue;
        rows.update("Point", point, {{"X", position.x}, {"Y", position.y}});
        if (explicit_position) ++result.explicit_positions;
        else if (fixed_paths) fixed_paths->push_back(rows.assembler().path(caption));
    }
}

MarkingCompletion normalize_placed_markings(LibraryImport& rows, LibraryImport::Node board,
        LibraryImport::Node component, bool rebuild_positions, bool show_fiducials,
        std::vector<std::string>* fixed_paths) {
    const auto pattern = rows.child(component, "Pattern");
    const auto drawings = pattern ? rows.child(*pattern, "Shapes") : std::nullopt;
    if (!drawings) return {};
    const auto shapes = rows.children(*drawings, "Shape");
    MarkingCompletion result;
    if (rebuild_positions && !pcb_standalone_hidden_markings(rows.integer("PcbPattern", *pattern, "Type")))
        rebuild_refdes_positions(rows, board, component, *pattern, shapes, show_fiducials, result, fixed_paths);
    const auto fields = rows.child(component, "UserFields");
    const auto users = fields ? rows.children(*fields, "UserField") : std::vector<LibraryImport::Node>{};
    const auto text_field = rows.field("TextLine", "Text");
    for (const auto drawing : shapes) {
        if (rows.integer("PcbPatternDrawing", drawing, "Type") != 7) continue;
        const auto mode = rows.integer("PcbPatternDrawing", drawing, "UserField");
        const auto property = pcb_bound_marking_property(mode);
        Value value;
        if (!property.name.empty()) value = property.footprint
            ? rows.get("PcbPattern", *pattern, property.name) : rows.get("PcbComponent", component, property.name);
        else if (mode >= pcb_first_user_marking && static_cast<std::uint64_t>(mode - pcb_first_user_marking) < users.size())
            value = rows.get("PcbUserField", users[static_cast<std::size_t>(mode - pcb_first_user_marking)], "Value");
        else continue;
        auto lines = rows.child(drawing, "TextLine");
        if (!lines) lines = rows.append("TextLines", drawing, "TextLine");
        const auto items = rows.children(*lines, "pt");
        if (items.empty()) {
            (void)rows.append("TextLine", *lines, "pt");
            ++result.texts;
            continue;
        }
        const auto text = rows.get("TextLine", items.front(), "Text");
        result.texts += items.size() != 1 || text != (std::holds_alternative<Null>(value) ? Value{u""} : value);
        rows.assembler().remove_optional(items.front(), text_field);
        for (std::size_t i = 1; i < items.size(); ++i) rows.assembler().erase_leaf(items[i]);
    }
    return result;
}

bool physical_drawing(std::int64_t kind) { return kind > 0 && kind != 7; }

std::int64_t compound_kind(std::int64_t declared) {
    return declared == 14 || declared == 15 || declared == static_via_type ? 0 : declared;
}

template<class Row, class PadShape, class DrawingKind, class HoleEnabled>
std::int64_t placement_kind(std::int64_t declared, std::span<const Row> pads, std::span<const Row> drawings,
        std::span<const Row> holes, PadShape shape, DrawingKind drawing_kind, HoleEnabled enabled) {
    if (pads.size() > 1 || std::ranges::any_of(drawings, [&](const auto& drawing) {
        return physical_drawing(drawing_kind(drawing));
    })) return compound_kind(declared);
    const auto physical_holes = std::ranges::count_if(holes, enabled);
    if (physical_holes == 1 && pads.empty()) return 15;
    if (physical_holes == 0 && pads.size() == 1) {
        if (shape(pads.front()) == 20) return 20;
        return declared == static_via_type ? static_via_type : 14;
    }
    return compound_kind(declared);
}

std::vector<Record> physical_members(const Record& owner, std::string_view collection, std::string_view member) {
    return owner.child_count(collection) ? owner.child(collection).children(member) : std::vector<Record>{};
}

bool shown_pcb_markings(const Record& component) {
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        if (optional_integer(component, pcb_marking_prefix(label, "_", side) + "Show", 0) != 2) return true;
    for (const auto& field : physical_members(component, "UserFields", "UserField"))
        for (const auto side : pcb_marking_sides)
            if (optional_integer(field, std::string(side) + "Show", 0) != 2) return true;
    return false;
}

bool component_only_settings(const Record& component, const Record& pattern) {
    if (pattern.number("OriginX") != 0. || pattern.number("OriginY") != 0.) return true;
    for (const auto name : {"HierarchyPath", "AssemblyExclude", "IntConRecords", "InternalConnections"})
        if (component.child_count(name) && component.child(name).child_count()) return true;
    return false;
}

} // namespace

std::int64_t pcb_placement_kind(LibraryImport& rows, std::int64_t declared,
        std::span<const LibraryImport::Node> pads, std::span<const LibraryImport::Node> drawings,
        std::span<const LibraryImport::Node> holes) {
    return placement_kind(declared, pads, drawings, holes,
        [&](auto pad) { return rows.integer("PcbPad", pad, "PadShape_New"); },
        [&](auto drawing) { return rows.integer("PcbPatternDrawing", drawing, "Type"); },
        [&](auto hole) { return rows.boolean("Hole", hole, "Enabled"); });
}

bool pcb_standalone_hidden_markings(std::int64_t kind) noexcept {
    return kind == 15 || kind == static_via_type || kind == 20;
}

void declare_pcb_marking_lines(RecordDefinition& row) { row.validate = validate_placed_marking_lines; }
void declare_pcb_marking_line(RecordDefinition& row) { row.projections.push_back({"Text", placed_marking_text}); }

void pcb_marking_dependents(const ValidationView& view, const Record& drawing, std::span<const NamedValue> edits,
        std::vector<Record>& records) {
    if (std::ranges::none_of(edits, [](const auto& entry) {
        return entry.name == "Type" || entry.name == "TextShow" || entry.name == "UserField";
    })) return;
    for (const auto& lines : view.children(drawing, "TextLine")) {
        validate_placed_marking_lines(view, lines);
        for (auto& line : view.children(lines, "pt")) records.push_back(std::move(line));
    }
}

std::vector<PcbAutomaticRefdes> complete_pcb_markings(LibraryImport& rows, LibraryImport::Node board, std::string_view format,
        const Diagnostics& diagnostics) {
    std::vector<PcbAutomaticRefdes> automatic;
    const auto components = rows.child(board, "Components");
    if (!components) return automatic;
    auto global = rows.child(board, "Userfields_Global");
    std::unordered_set<std::u16string> known;
    if (global) for (const auto field : rows.children(*global, "UserField"))
        known.insert(pcb_marking_field_key(std::get<std::u16string>(rows.get("PcbGlobalUserField", field, "Name"))));

    bool named = false, added = false;
    const auto settings = rows.child(board, "Settings");
    const bool show_fiducials = !settings || !pcb_placement_frame::present(rows, *settings, "PcbSettings", "ShowCompFiducials")
        || rows.boolean("PcbSettings", *settings, "ShowCompFiducials");
    MarkingCompletion refreshed;
    std::vector<std::string> fixed_paths;
    const auto placements = rows.children(*components, "Component");
    for (std::size_t index = 0; index < placements.size(); ++index) {
        const auto component = placements[index];
        if (!rows.boolean("PcbComponent", component, "Enabled")) continue;
        const auto normalized = normalize_placed_markings(rows, board, component, format == "asc" || format == "dip",
                                                          show_fiducials, diagnostics.report ? &fixed_paths : nullptr);
        refreshed.texts += normalized.texts;
        refreshed.explicit_positions += normalized.explicit_positions;
        if (normalized.automatic) {
            auto target = *normalized.automatic;
            target.component = index;
            automatic.push_back(target);
        }
        const auto fields = rows.child(component, "UserFields");
        if (!fields) continue;
        for (const auto field : rows.children(*fields, "UserField")) {
            auto name = std::get<std::u16string>(rows.get("PcbUserField", field, "Name"));
            auto key = pcb_marking_field_key(name);
            if (key.empty()) {
                name = u"Untitled";
                key = u"untitled";
                rows.update("PcbUserField", field, {{"Name", name}});
                named = true;
            }
            if (!known.insert(key).second) continue;
            if (!global) global = rows.append("PcbGlobalUserFields", board, "Userfields_Global");
            (void)rows.append("PcbGlobalUserField", *global, "UserField", {{"Name", std::move(name)},
                {"SilkShow", std::int64_t{2}}, {"SilkAlign", std::int64_t{7}},
                {"AssyShow", std::int64_t{2}}, {"AssyAlign", std::int64_t{7}}});
            added = true;
        }
    }
    if (!diagnostics.report) return automatic;
    if (refreshed.texts)
        diagnostics.report->notices.push_back({"pcb-bound-marking-text", std::string(format),
            "Refreshed " + std::to_string(refreshed.texts) + " bound marking text records from their placed component.",
            {}, "The drawing geometry and appearance remain.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    if (refreshed.explicit_positions)
        diagnostics.report->notices.push_back({"pcb-generated-refdes-position", std::string(format),
            "Rebuilt " + std::to_string(refreshed.explicit_positions) + " generated reference designation positions from their explicit marking settings.",
            {}, "The authored marking position is retained.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    if (!fixed_paths.empty())
        diagnostics.report->notices.push_back({"pcb-generated-refdes-edge-position", std::string(format),
            "Rebuilt " + std::to_string(fixed_paths.size()) + " generated reference designation positions from their footprint bounds.",
            std::move(fixed_paths), "The selected marking placement is retained.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    const auto report = [&](std::string rule, std::string message) {
        diagnostics.report->notices.push_back({std::move(rule), std::string(format), std::move(message), {},
            "Field text and individual marking settings are retained.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    };
    if (named) report("empty-user-field-name", "Named blank placed component fields Untitled.");
    if (added) report("user-field-marking-defaults", "Initialized missing hidden global marking settings for placed fields.");
    return automatic;
}

std::int64_t project_pcb_placement_kind(const Record& component, const ExportNotices& notices) {
    const auto pattern = component.child("Pattern");
    const auto declared = pattern.integer("Type");
    if (!optional_boolean(component, "Enabled", true)) return declared;
    auto kind = compound_kind(declared);
    if (!pattern.child_count("Pads") || pattern.child("Pads").child_count("Pad") <= 1) {
        const auto pads = physical_members(pattern, "Pads", "Pad");
        const auto drawings = physical_members(pattern, "Shapes", "Shape");
        const auto holes = physical_members(pattern, "Holes", "Hole");
        kind = placement_kind(declared, std::span{pads}, std::span{drawings}, std::span{holes},
            [](const Record& pad) { return pad.integer("PadShape_New"); },
            [](const Record& drawing) { return drawing.integer("Type"); },
            [](const Record& hole) { return hole.boolean("Enabled"); });
    }
    if (kind != declared)
        notices.add("standalone-object-normalization", "Derived the placement kind from its physical geometry.", component,
            "Physical geometry, style selection and connectivity remain available.", Severity::info);
    if (pcb_standalone_hidden_markings(kind) && shown_pcb_markings(component))
        notices.add("standalone-marking-visibility", "Standalone placement markings are hidden in this output.", component,
            "The authored marking text and offsets remain available.");
    if ((kind == 15 || kind == static_via_type) && component_only_settings(component, pattern))
        notices.add("standalone-object-data", "A receiving editor initializes component-only settings on this placement.", component,
            "The authored origin and component selections remain available in the source document.");
    return kind;
}

bool hide_pcb_standalone_markings(LibraryImport& rows, LibraryImport::Node component) {
    bool changed = false;
    const auto hide = [&](std::string_view type, LibraryImport::Node node, std::string name) {
        const auto field = rows.field(type, name);
        if (rows.assembler().has(node, field) && rows.assembler().get(node, field) == Value{std::int64_t{2}}) return;
        rows.update(type, node, {{std::move(name), std::int64_t{2}}});
        changed = true;
    };
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        hide("PcbComponent", component, pcb_marking_prefix(label, "_", side) + "Show");
    if (const auto fields = rows.child(component, "UserFields"))
        for (const auto field : rows.children(*fields, "UserField")) for (const auto side : pcb_marking_sides)
            hide("PcbUserField", field, std::string(side) + "Show");
    return changed;
}

bool initialize_pcb_standalone_origin(LibraryImport& rows, LibraryImport::Node pattern) {
    if (rows.number("PcbPattern", pattern, "OriginX") == 0. && rows.number("PcbPattern", pattern, "OriginY") == 0.)
        return false;
    rows.update("PcbPattern", pattern, {{"OriginX", 0.}, {"OriginY", 0.}});
    return true;
}

void index_pcb_hierarchy_block(PcbHierarchyBlocks& blocks, std::int64_t id, LibraryImport::Node block) {
    const auto [selection, unique] = blocks.emplace(id, block);
    if (!unique) selection->second.reset();
}

bool bind_pcb_hierarchy_path(LibraryImport& rows, LibraryImport::Node component, const PcbHierarchyBlocks& blocks,
        std::span<const std::int64_t> steps, std::int64_t hidden_id, std::int64_t pattern_type, std::size_t& unavailable) {
    const auto path = rows.append("SchematicHierarchyPath", component, "HierarchyPath");
    if (hidden_id < 0 || pattern_type == 15 || pattern_type == 16 || steps.empty()) return true;
    if (steps.back() != hidden_id) return false;
    for (const auto id : steps.first(steps.size() - 1)) {
        const auto block = blocks.find(id);
        if (block != blocks.end() && block->second) {
            const auto step = rows.append("SchematicHierarchyPathItem", path, "Item");
            rows.resolve(step, "Block", *block->second);
        } else {
            (void)rows.append("SchematicHierarchyPathItem", path, "Item", {{"Block", UnresolvedReference{{{"Id", id}}}}});
            ++unavailable;
        }
    }
    return true;
}

void report_pcb_hierarchy_paths(const Diagnostics& diagnostics, std::string_view format, std::size_t unavailable) {
    if (unavailable && diagnostics.report)
        diagnostics.report->notices.push_back({"unresolved-hierarchy-block", std::string(format),
            "Some schematic hierarchy block identities are missing or ambiguous (" + std::to_string(unavailable) + ").",
            {}, "The saved block IDs remain available for repair.", Severity::warning,
            Operation::import_, diagnostics.file, diagnostics.label});
}

PcbInternalConnectionImport::PcbInternalConnectionImport(LibraryImport& rows, Node component, std::span<const Node> pads)
    : rows_(rows), definitions_(rows.append("PcbInternalConnectionDefinitions", component, "IntConRecords")),
      policies_(rows.append("PcbInternalConnectionPolicies", component, "InternalConnections")), pads_(pads),
      groups_(pads.size()), flags_(pads.size()) {
    if (pads.size() < 2) return;
    std::map<std::u16string, std::size_t> labels;
    for (std::size_t i = 0; i < pads.size(); ++i) {
        if (rows.integer("PcbPad", pads[i], "PadShape_New") == 20) continue;
        auto label = std::get<std::u16string>(rows.get("PcbPad", pads[i], "StringNumber"));
        std::erase_if(label, [](char16_t ch) { return ch == u' ' || ch == u'@'; });
        const auto [same, unique] = labels.emplace(std::move(label), i);
        if (!unique) groups_.join(same->second, i);
    }
}

void PcbInternalConnectionImport::add_pair(std::size_t first, std::size_t second) {
    groups_.join(first, second);
    const auto pair = rows_.append("PcbInternalConnectionDefinition", definitions_, "Item");
    rows_.resolve(pair, "Pad1", pads_[first]);
    rows_.resolve(pair, "Pad2", pads_[second]);
}

PcbInternalConnectionImport::PolicyResult PcbInternalConnectionImport::apply_policy(std::vector<std::size_t> members, bool connect_all) {
    if (members.empty()) return PolicyResult::applied;
    std::ranges::sort(members);
    const auto unique = std::ranges::unique(members);
    members.erase(unique.begin(), unique.end());
    const auto group = groups_.root(members.front());
    if (members.size() != groups_.size(group) || std::ranges::any_of(members, [&](auto member) { return groups_.root(member) != group; }))
        return PolicyResult::inconsistent_members;
    if (flags_[group] && *flags_[group] != connect_all) return PolicyResult::conflicting_flags;
    flags_[group] = connect_all;
    return PolicyResult::applied;
}

void PcbInternalConnectionImport::finish() {
    std::vector<bool> emitted(pads_.size());
    for (std::size_t i = 0; i < pads_.size(); ++i) {
        const auto group = groups_.root(i);
        if (emitted[group] || !groups_.size(group)) continue;
        emitted[group] = true;
        const auto policy = rows_.append("PcbInternalConnectionPolicy", policies_, "IntCon", {{"ConnectAll", flags_[group].value_or(false)}});
        rows_.resolve(policy, "Pad", pads_[i]);
    }
}

} // namespace diptrace::detail
