#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/detail/library_output.hpp>

namespace diptrace::detail {

// Scalar projection shared across the ASC dialects. Each adapter owns field
// order, receiver-specific geometry, and any layout-dependent compatibility data.
class AscFieldOutput {
protected:
    AscFieldOutput(asc::Encoding encoding, const Diagnostics& diagnostics, std::ostream* stream = nullptr);

    asc::Writer out;
    ExportNotices notices;
    std::string_view record_prefix;

    std::u16string finish_output();
    void begin(std::string_view name);
    void real(double value);
    void count(std::size_t value);
    std::u16string project(std::u16string value, const Record& owner) const;
    void text_value(std::u16string value, const Record& owner);
    void scalar(const Value& value, const Record& owner);
    void arguments(const Value& value, const Record& owner);
    void value(std::string_view name, const Value& data, const Record& owner);
    void field(const Record& record, std::string_view name, std::string_view source = {});
    void fields(const Record& record, std::initializer_list<std::string_view> names);
    void optional_text(const Record& record, std::string_view name);
    void grid_cell_text(const Record&, std::string_view line_list, std::string_view line);
    void pad_terminals(const Record& owner);
    void mask_segments(const Record& owner);
    std::int64_t mask_state(const Record& pad, std::string_view name);
    void categories(const Record& library);

private:
    asc::Encoding encoding_;
};

} // namespace diptrace::detail
