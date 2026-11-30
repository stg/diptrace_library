#include "pcb_xml_input.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_static_via.hpp"

namespace diptrace::detail {

PcbXmlInput::PlacementLinks& PcbXmlInput::placement_links() {
    auto& links = placements_.back().links;
    if (!links) links = std::make_unique<PlacementLinks>();
    return *links;
}

bool PcbXmlInput::placement_link_record(Frame& row) {
    auto& f = row.fields;
    const auto number = [&] { return XMLValue(row.content, XMLRole::number, row.position).integer(); };
    switch (row.tag) {
    case Tag::hierarchy_step:
        placement_links().hierarchy.push_back(number());
        break;
    case Tag::assembly_exclusion:
        placement_links().exclusions.push_back(number());
        break;
    case Tag::internal_pair:
        placement_links().pairs.push_back({f.required("X").integer(), f.required("Y").integer(), row.position});
        break;
    case Tag::internal_member:
        placement_links().policies.back().pads.push_back(number());
        break;
    case Tag::internal_policy:
        placement_links().policies.back().connect_all = f.boolean("ConnectAll", false);
        break;
    case Tag::internal_ratline:
        (void)f.required("X").integer();
        (void)f.required("Y").integer();
        break;
    default:
        return false;
    }
    return true;
}

void PcbXmlInput::finish_placement_links() {
    if (placements_.empty()) return;
    const auto variants = rows_.children(*rows_.child(board(), "AssemblyVariants"), "AssemblyVariant");
    std::size_t unavailable_blocks = 0, unavailable_variants = 0;
    bool ignored_links = false;
    std::vector<Node> pads;
    for (const auto& placement : placements_) {
        const auto node = placement.node;
        const auto hidden = rows_.integer("PcbComponent", node, "HiddenId");
        const auto kind = rows_.integer("PcbPattern", *rows_.child(node, "Pattern"), "Type");
        const bool standalone = kind == 15 || kind == static_via_type || placement.type == 15 || placement.type == static_via_type;
        const auto* links = standalone ? nullptr : placement.links.get();
        if (standalone && placement.links) {
            const auto& saved = *placement.links;
            ignored_links |= !saved.hierarchy.empty() || !saved.exclusions.empty() || !saved.pairs.empty() || !saved.policies.empty();
        }
        const auto steps = links ? std::span<const std::int64_t>{links->hierarchy} : std::span<const std::int64_t>{};
        if (!bind_pcb_hierarchy_path(rows_, node, hierarchy_blocks_, steps, hidden, kind, unavailable_blocks))
            throw xml::Error(placement.position, "PCB hierarchy path does not end with the component identity");
        if (links && !links->exclusions.empty()) {
            const auto list = rows_.append("PcbAssemblyExclusions", node, "AssemblyExclude");
            for (const auto position : links->exclusions) {
                const auto member = rows_.append("PcbAssemblyExclusion", list, "Item");
                bind_pcb_position(rows_, member, "PcbAssemblyExclusion", "Variant", variants, position, unavailable_variants);
            }
        }

        pads.clear();
        if (!standalone)
            for (auto position = placement.pad_begin; position < placement.pad_end; ++position) pads.push_back(pads_[position].pad);
        PcbInternalConnectionImport connections(rows_, node, pads);
        if (links) {
            const auto index = [&](std::int64_t key, xml::Position at) {
                const auto found = placement.pads.find(key);
                if (found == placement.pads.end()) throw xml::Error(at, "unresolved PCB internal connection pad");
                return found->second - placement.pad_begin;
            };
            for (const auto& pair : links->pairs) connections.add_pair(index(pair.first, pair.position), index(pair.last, pair.position));
            for (const auto& policy : links->policies) {
                std::vector<std::size_t> members;
                members.reserve(policy.pads.size());
                for (const auto key : policy.pads) members.push_back(index(key, policy.position));
                switch (connections.apply_policy(std::move(members), policy.connect_all)) {
                case PcbInternalConnectionImport::PolicyResult::applied: break;
                case PcbInternalConnectionImport::PolicyResult::inconsistent_members:
                    throw xml::Error(policy.position, "saved PCB connection policy disagrees with current pad connectivity");
                case PcbInternalConnectionImport::PolicyResult::conflicting_flags:
                    throw xml::Error(policy.position, "saved PCB connection group has contradictory policies");
                }
            }
        }
        connections.finish();
    }
    report_pcb_hierarchy_paths(diagnostics_, "dipxml", unavailable_blocks);
    if (ignored_links && diagnostics_.report)
        diagnostics_.report->notices.push_back({"standalone-object-data", "dipxml",
            "Initialized component-only selections for standalone placements.", {},
            "Physical geometry and pad connections are retained.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
    if (unavailable_variants && diagnostics_.report)
        diagnostics_.report->notices.push_back({"unresolved-assembly-variant", "dipxml", "Assembly exclusions refer to unavailable named variants.",
            {}, "Assign a current variant or clear the selection.", Severity::warning, Operation::import_, diagnostics_.file, diagnostics_.label});
}

} // namespace diptrace::detail
