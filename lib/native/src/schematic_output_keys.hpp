#pragma once

#include <diptrace/detail/record_hash.hpp>
#include <diptrace/value.hpp>
#include <span>
#include <unordered_map>

namespace diptrace::detail {

using OutputKeys = std::unordered_map<Record, std::int64_t, RecordHash>;
using SchematicSourcePadKeys = std::unordered_map<std::int64_t, std::size_t>;
class SchematicOutputRecords;
class ExportNotices;

// File keys are disposable, with a separate namespace for each wire owner.
// Every table omits keys needed to keep unresolved references unavailable.
struct SchematicKeyPlan {
    explicit SchematicKeyPlan(const Record& schematic, const SchematicOutputRecords* records = nullptr,
                              const ExportNotices* notices = nullptr, bool include_component_styles = false);
    std::int64_t ordinal(const Record& row) const;
    std::optional<std::int64_t> replacement_pad_number(const Record& pin) const;
    std::optional<Record> repaired_connector(const Record& pin) const;
    std::optional<Record> projected_hierarchy_page(const Record& part) const;
    OutputKeys parts, nets, buses, connectors, groups, wires;

private:
    const SchematicOutputRecords* records_;
    std::unordered_map<Record, Record, RecordHash> repaired_connectors_, hierarchy_pages_;
};

std::vector<Record> schematic_children(const Record& owner, std::string_view collection, std::string_view kind);
SchematicSourcePadKeys schematic_source_pad_keys(std::span<const Record> pads);
std::int64_t selector_integer(const UnresolvedReference& missing, std::string_view name);
std::int64_t output_key(const OutputKeys& keys, const Value& selection, std::string_view selector = "Index",
                     std::int64_t fallback = -1);
std::int64_t output_ordinal(const Record&, std::string_view binding, std::string_view field,
                            std::size_t size, std::string_view format);

struct WireSelectors { std::int64_t mode, object, point, owner; };
struct RouteSelection { std::int64_t line, point; };
struct PartPinSelection { std::int64_t part, pin; };
struct SignalSelection { std::int64_t type, index; };

WireSelectors output_wire_end(const Record& wire, bool first, bool bus, const SchematicKeyPlan&);
RouteSelection output_active_route(const Record& owner, const SchematicKeyPlan&, std::string_view format);
PartPinSelection output_net_member(const Record& member, const SchematicKeyPlan&);
SignalSelection output_signal(const Record& signal, const SchematicKeyPlan&);
std::int64_t output_pin_number(const Record& pin, const SchematicKeyPlan&, bool* unbound_pad = nullptr);
bool selects_interior_schematic_pad(std::int64_t number, std::size_t pad_count) noexcept;
std::int64_t output_unavailable_pad_number(const Record& pin, std::int64_t number, std::size_t pad_count,
                                           const ExportNotices& notices);
std::int64_t output_hierarchy_page(const Record& part, const SchematicKeyPlan&, std::size_t pages, std::string_view format);
std::int64_t output_page_hidden_id(const Record& part, const SchematicKeyPlan&);

} // namespace diptrace::detail
