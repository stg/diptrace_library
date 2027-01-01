#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/record.hpp>
#include <diptrace/text.hpp>
#include <diptrace/units.hpp>
#include <diptrace/wire.hpp>
#include <array>
#include <limits>
#include <unordered_map>
#include <vector>

namespace diptrace::detail {

class ExportNotices {
public:
    ExportNotices(const Diagnostics& diagnostics, std::string_view format);
    bool enabled() const noexcept { return diagnostics_.report != nullptr; }
    void add(std::string_view rule, std::string_view message, const Record& record,
             std::string_view recoverability, Severity severity = Severity::warning) const;
private:
    const Diagnostics& diagnostics_;
    std::string format_;
    mutable std::size_t indexed_;
    // Report entries own the strings. Index their positions so growth does
    // not invalidate references and hash collisions can be checked exactly.
    mutable std::unordered_multimap<std::size_t, std::size_t> paths_;
};

struct LibraryFrame {
    geometry::Point center{0, 0};
    double width = .0001, height = .0001;
};
struct PhysicalProjection;
LibraryFrame library_frame(const Record& pattern, const PhysicalProjection& projection, LengthScale units);
double optional_number(const Record& record, std::string_view field, double fallback);
bool optional_boolean(const Record& record, std::string_view field, bool fallback);
std::int64_t optional_integer(const Record& record, std::string_view field, std::int64_t fallback);
text::Style library_text_style(const Record& record, std::u16string_view family,
                               bool fractional_size, bool monospaced);
void report_font_projection(ExportNotices& notices, const Record& record, bool fractional_size, bool monospaced);
void report_supplier_omissions(ExportNotices& notices, const Record& supplier);
void report_cached_user_field_label_omissions(const ExportNotices& notices, const Record& part);
void write_binary_design_supplier(wire::Writer&, const Record& owner, bool prices);
void report_library_omissions(ExportNotices& notices, const Record& pattern, bool internal_connections = true);
void report_unattached_component_pads(ExportNotices& notices, const Record& component);
[[nodiscard]] bool is_default_secondary_schematic_footprint(const Record& pattern);
[[nodiscard]] bool is_empty_secondary_schematic_projection(const Record& source, const Record& reopened);
[[nodiscard]] bool is_legacy_unattached_net_port_projection(const Record& source, const Record& reopened);
void report_omitted_component_symbol_header(const ExportNotices& notices, const Record& part);
struct ComponentSymbolHeader {
    std::u16string name, refdes;
    bool shares_entry_header;
};
ComponentSymbolHeader component_symbol_header(const ExportNotices& notices, const Record& part,
                                              const Record& component, bool primary);
const Record& component_symbol_user_fields_owner(const ExportNotices& notices, const Record& part,
                                                 const Record& component, bool primary);

enum class LibrarySlotKind { pad, drawing, hole };
struct LibrarySlotOptions {
    std::size_t max_slots = std::numeric_limits<std::size_t>::max();
    bool inactive_pins = true;
    bool inactive_dimensions = true;
};

// Output positions can have gaps where an unavailable selector must stay unassigned.
class LibraryFootprintSlots {
public:
    LibraryFootprintSlots() = default;
    explicit LibraryFootprintSlots(const Record& pattern, const Record& component = {}, LibrarySlotOptions options = {});
    std::size_t reserved(LibrarySlotKind kind = LibrarySlotKind::pad) const;
    std::int64_t position(std::int64_t ordinal_key, LibrarySlotKind kind = LibrarySlotKind::pad) const;
    bool occupied(std::int64_t key, LibrarySlotKind kind = LibrarySlotKind::pad) const;
    std::int64_t pin(ExportNotices&, const Record&) const;

private:
    struct Slots {
        std::size_t count = 0;
        std::vector<std::int64_t> positions;
    };
    std::array<Slots, 3> arrays_;
    Record unattached_component_;
};

// If supplied, the emitted targets occupy consecutive keys starting at offset.
std::int64_t local_position(ExportNotices& notices, const Record& source, std::string_view reference,
                            std::int64_t offset, std::optional<std::size_t> emitted_targets = {},
                            std::optional<std::int64_t> maximum_key = {});
std::array<std::int64_t, 4> dimension_endpoint(ExportNotices& notices, const Record& source, std::string_view side,
                                              const LibraryFootprintSlots& slots);

} // namespace diptrace::detail
