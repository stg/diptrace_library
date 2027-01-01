#pragma once

#include "pcb_pad_sets.hpp"

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/text.hpp>

#include <array>
#include <map>

namespace diptrace::detail {

class ExportNotices;

// Classify the physical content of a live placement after boundary rows
// have been consumed. Library footprint kinds remain independent.
[[nodiscard]] std::int64_t pcb_placement_kind(LibraryImport&, std::int64_t declared,
    std::span<const LibraryImport::Node> pads, std::span<const LibraryImport::Node> drawings,
    std::span<const LibraryImport::Node> holes);
[[nodiscard]] bool pcb_standalone_hidden_markings(std::int64_t kind) noexcept;
[[nodiscard]] std::int64_t project_pcb_placement_kind(const Record& component, const ExportNotices&);
bool hide_pcb_standalone_markings(LibraryImport&, LibraryImport::Node component);
bool initialize_pcb_standalone_origin(LibraryImport&, LibraryImport::Node pattern);
void omit_empty_pcb_paste_segments(RecordInit&);
struct PcbAutomaticRefdes {
    std::size_t component;
    geometry::Point dimensions, center;
    double axes_angle;
    std::array<std::optional<std::size_t>, 2> drawings;
    geometry::Point printed_center{};
};

std::vector<PcbAutomaticRefdes> complete_pcb_markings(LibraryImport&, LibraryImport::Node board,
    std::string_view format, const Diagnostics&);
void rebuild_pcb_automatic_refdes(const Document&, std::span<const PcbAutomaticRefdes>,
    const Diagnostics&, std::optional<int> dip_version = {}, const text::Layout* layout = nullptr);
void declare_pcb_marking_lines(RecordDefinition&);
void declare_pcb_marking_line(RecordDefinition&);
void pcb_marking_dependents(const ValidationView&, const Record& drawing, std::span<const NamedValue>,
    std::vector<Record>&);

using PcbHierarchyBlocks = std::map<std::int64_t, std::optional<LibraryImport::Node>>;

void index_pcb_hierarchy_block(PcbHierarchyBlocks&, std::int64_t, LibraryImport::Node);
bool bind_pcb_hierarchy_path(LibraryImport&, LibraryImport::Node component, const PcbHierarchyBlocks&,
    std::span<const std::int64_t> steps, std::int64_t hidden_id, std::int64_t pattern_type, std::size_t& unavailable);
void report_pcb_hierarchy_paths(const Diagnostics&, std::string_view format, std::size_t unavailable);

// Saved pairs add edges to the pad-label topology. A saved group can specify a
// policy only for one complete group of the resulting connected pads.
class PcbInternalConnectionImport {
public:
    using Node = LibraryImport::Node;
    enum class PolicyResult { applied, inconsistent_members, conflicting_flags };

    PcbInternalConnectionImport(LibraryImport&, Node component, std::span<const Node> pads);
    void add_pair(std::size_t first, std::size_t second);
    PolicyResult apply_policy(std::vector<std::size_t> members, bool connect_all);
    void finish();

private:
    LibraryImport& rows_;
    Node definitions_, policies_;
    std::span<const Node> pads_;
    PcbPadSets groups_;
    std::vector<std::optional<bool>> flags_;
};

} // namespace diptrace::detail
