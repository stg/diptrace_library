#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/record.hpp>
#include <diptrace/text.hpp>
#include <diptrace/wire.hpp>
#include <array>
#include <limits>
#include <unordered_map>
#include <vector>

namespace diptrace::detail {

class ExportNotices {
public:
    ExportNotices(const Diagnostics& diagnostics, std::string_view format);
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
LibraryFrame library_frame(const Record& pattern, double (*project)(double) = nullptr);
LibraryFrame library_asc_frame(const Record& pattern);
double optional_number(const Record& record, std::string_view field, double fallback);
bool optional_boolean(const Record& record, std::string_view field, bool fallback);
std::int64_t optional_integer(const Record& record, std::string_view field, std::int64_t fallback);
text::Style library_text_style(const Record& record, std::u16string_view family,
                               bool fractional_size, bool monospaced);
void report_font_projection(ExportNotices& notices, const Record& record, bool fractional_size, bool monospaced);
void report_supplier_omissions(ExportNotices& notices, const Record& supplier);
void write_binary_design_supplier(wire::Writer&, const Record& owner, bool prices);
void report_library_omissions(ExportNotices& notices, const Record& pattern, bool internal_connections = true);

// Output-only pad positions for component libraries with unavailable pin keys.
class LibraryPadSlots {
public:
    LibraryPadSlots() = default;
    LibraryPadSlots(const Record& component, std::size_t pad_count,
                    std::size_t max_slots = std::numeric_limits<std::size_t>::max());
    std::size_t reserved() const;
    std::int64_t position(std::int64_t ordinal_key) const;
    std::int64_t pin(ExportNotices&, const Record&) const;

private:
    std::size_t pad_count_ = 0;
    std::vector<std::int64_t> positions_;
};

// If supplied, the emitted targets occupy consecutive keys starting at offset.
std::int64_t local_position(ExportNotices& notices, const Record& source, std::string_view reference,
                            std::int64_t offset, std::optional<std::size_t> emitted_targets = {});
std::array<std::int64_t, 4> dimension_endpoint(ExportNotices& notices, const Record& source, std::string_view side,
                                              const LibraryPadSlots& pads = {});

} // namespace diptrace::detail
