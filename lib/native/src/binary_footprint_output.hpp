#pragma once

#include <diptrace/detail/library_output.hpp>
#include <diptrace/model.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

void write_binary_pad_terminals(wire::Writer& out, const Record& owner);
void write_binary_paste_segments(wire::Writer& out, const Record& owner);

// Shared current physical records. LIB and ELI choose their own header,
// parameter order, revision gates and metadata around these records.
class BinaryFootprintOutput {
protected:
    static constexpr std::size_t max_array_count = 1'000'000;
    BinaryFootprintOutput(const Diagnostics& diagnostics, std::string_view format,
                          const text::Layout* text_layout, bool links, bool fonts, std::ostream* stream);

    wire::Writer out;
    const bool extended_fonts, drawing_pad_links;
    text::Layout layout;
    ExportNotices notices;

    static std::int32_t integral(const Value& value);
    LibraryFrame footprint_frame(const Record& pattern);
    [[nodiscard]] double position(double value, bool x) const;
    void write_revision_token();
    void notice(std::string_view rule, std::string_view message, const Record& record,
                std::string_view recoverability, Severity severity = Severity::warning);
    double number(const Record& r, std::string_view name, double fallback) const;
    bool boolean(const Record& r, std::string_view name, bool fallback) const;
    std::int64_t integer(const Record& r, std::string_view name, std::int64_t fallback) const;
    void integers(const Record& r, std::initializer_list<std::string_view> names);
    void numbers(const Record& r, std::initializer_list<std::string_view> names);
    void flags(const Record& r, std::initializer_list<std::string_view> names);
    void texts(const Record& r, std::initializer_list<std::string_view> names);
    void count(std::size_t n);
    void optional_text(const Record& r, std::string_view name);
    void points(const Record& r, std::string_view kind, bool shifted = false);
    void text_lines(const Record& r);
    void terminals(const Record& r);
    void segments(const Record& r);
    int link(const Record& r, std::string_view name, int offset, std::optional<std::size_t> emitted_targets = {});
    void model(const Record& p);
    void physical_arrays(const Record& p, bool save_disabled_dimensions, const LibraryFootprintSlots& slots = {});
    void physical_groups(const Record& p, bool translate_empty = false);
    void user_fields(const Record& owner);
    void classifications(const Record& owner, std::string_view name);
    void possible_names(const Record& owner);
    void verification(const Record& owner);
    void supplier(const std::optional<Record>& record);
    void color(std::int64_t value, const Record& record);

private:
    Document defaults_;
    Record pad_boundary_, drawing_boundary_, empty_model_;
    geometry::Point origin_{};
    std::array<std::int64_t, 2> center_ticks_{};

    void pad(const Record& p, int index);
    text::Style style(const Record& r, std::u16string_view family) const;
    static std::optional<geometry::Bounds> text_bounds(const Record& shape, const void* state);
    void font_adaptation(const Record& r);
    void font_extension(const Record& r);
    void drawing(const Record& r, const LibraryFootprintSlots& slots);
    void dimension(const Record& r, const LibraryFootprintSlots& slots);
};

} // namespace diptrace::detail
