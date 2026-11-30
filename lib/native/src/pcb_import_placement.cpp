#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/detail/library_output.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {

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
