#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/record_hash.hpp>
#include <diptrace/record.hpp>

#include <span>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {

class ExportNotices;
enum class SchematicOutputProfile { all, compact, xml };

void report_omitted_schematic_resources(const Record& cache, const ExportNotices& notices,
                                       std::span<const Record> retained_footprints = {});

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
    bool omits(const Record& row) const;
    bool changed(const Record& owner, std::string_view collection) const;
    void omit_projected_drawing(const Record&);
    void report(const Diagnostics&, std::string_view format = "asc") const;

private:
    void collect(const Record& owner, std::string_view collection, std::string_view kind, bool boundaries = false);
    void omit(const Record& row);
    void check_incoming(const Record& row, bool allow_unavailable_pin_pad = false) const;
    void select_footprints(std::span<const Record> parts, const ExportNotices* notices);
    void project_footprint_assignments(const ExportNotices* notices);

    std::unordered_map<Record, std::vector<std::size_t>, RecordHash> ordinals_;
    std::unordered_set<Record, RecordHash> omitted_;
    std::vector<Record> omitted_order_;
    std::unordered_map<Record, Record, RecordHash> footprints_;
    std::unordered_map<Record, std::int64_t, RecordHash> replacement_pad_numbers_;
};

} // namespace diptrace::detail
