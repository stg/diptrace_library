#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/conversion.hpp>
#include <diptrace/detail/record_hash.hpp>
#include <diptrace/record.hpp>

#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {

class ExportNotices;
enum class SchematicOutputProfile { all, compact, xml };

bool empty_schematic_symbol_drawing(const Record&);
std::u16string project_schematic_pin_label(const Record& pin, std::u16string label, const Record* target,
                                          std::span<const Record> live_pads, const ExportNotices& notices);

// Save-time membership and ordinals for collections with omitted records.
// All retained values and relationships still belong to the source document.
class SchematicOutputRecords {
public:
    SchematicOutputRecords() = default;
    SchematicOutputRecords(const Record& schematic, SchematicOutputProfile profile, const ExportNotices* notices = nullptr);
    SchematicOutputRecords(const Record& schematic, bool compact_inactive, const ExportNotices* notices = nullptr)
        : SchematicOutputRecords(schematic, compact_inactive ? SchematicOutputProfile::compact : SchematicOutputProfile::all, notices) {}

    std::vector<Record> children(const Record& owner, std::string_view collection, std::string_view kind) const;
    std::size_t ordinal(const Record& row) const;
    Record footprint(const Record& part) const;
    std::optional<std::int64_t> replacement_pad_number(const Record& pin) const;
    void project_inherited_cache_pad_numbers(const Record& schematic, const ExportNotices& notices);
    bool omits(const Record& row) const;
    bool changed(const Record& owner, std::string_view collection) const;
    void omit_projected_drawing(const Record&);
    void report(const Diagnostics&, std::string_view format = "asc") const;
    void report_omitted_resources(const Record& schematic, const ExportNotices&,
                                  std::optional<asc::Encoding> asc_encoding = {}) const;

private:
    void collect(const Record& owner, std::string_view collection, std::string_view kind, bool boundaries = false);
    void omit(const Record& row);
    void check_incoming(const Record& row, bool allow_unavailable_pin_pad = false) const;
    void select_footprints(std::span<const Record> parts, const ExportNotices* notices);
    void project_footprint_assignments(const ExportNotices* notices);
    bool reconstructs_omitted_catalogue(const Record& schematic, const Record& catalogue,
                                        std::optional<asc::Encoding> asc_encoding) const;

    std::unordered_map<Record, std::vector<std::size_t>, RecordHash> ordinals_;
    std::unordered_set<Record, RecordHash> omitted_;
    std::vector<Record> omitted_order_;
    std::unordered_map<Record, Record, RecordHash> footprints_;
    std::unordered_map<Record, std::int64_t, RecordHash> replacement_pad_numbers_;
};

} // namespace diptrace::detail
