#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/detail/library_output.hpp>

namespace diptrace::detail {

inline constexpr int dip_minimum_priority_revision = 60;
inline constexpr std::array<int, 4> dipxml_minimum_priority_version{5, 2, 0, 1};
inline constexpr std::string_view pcb_minimum_priority_rule = "pcb-net-class-priority-minimum";

inline Severity priority_adjustment_severity(std::int64_t priority, bool active) {
    return priority < 0 || active ? Severity::warning : Severity::info;
}

inline void normalize_pcb_routing_priority(LibraryImport& rows, LibraryImport::Node net_class,
        const Diagnostics& diagnostics, std::string_view format) {
    constexpr auto type = "PcbNetClass";
    const auto value = rows.integer(type, net_class, "PriorityValue");
    if (value >= 1) return;
    rows.update(type, net_class, {{"PriorityValue", std::int64_t{1}}});
    if (diagnostics.report) diagnostics.report->notices.push_back({std::string(pcb_minimum_priority_rule),
        std::string(format), "Raised a saved net-class routing priority to the minimum of one.",
        {rows.assembler().path(net_class) + "/PriorityValue"}, "The class and its routing selections are retained.",
        priority_adjustment_severity(value, rows.boolean(type, net_class, "RoutePriority")),
        Operation::import_, diagnostics.file, diagnostics.label});
}

inline std::int64_t projected_pcb_routing_priority(const Record& net_class, bool minimum, const ExportNotices& notices) {
    const auto value = optional_integer(net_class, "PriorityValue", 0);
    if (!minimum || value >= 1) return value;
    const auto severity = net_class.has("PriorityValue")
        ? priority_adjustment_severity(value, optional_boolean(net_class, "RoutePriority", false)) : Severity::info;
    notices.add(pcb_minimum_priority_rule, "Saved a net-class routing priority at the destination minimum of one.",
        net_class, "Older output profiles can represent the earlier priority values.", severity);
    return 1;
}

} // namespace diptrace::detail
