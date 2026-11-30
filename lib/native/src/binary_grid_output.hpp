#pragma once

#include <diptrace/record.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

struct BinaryGridRecords {
    std::vector<Record> columns, rows, cells;
};

void write_binary_grid_axes(wire::Writer&, const BinaryGridRecords&, bool title);
void write_binary_grid_text(wire::Writer&, const Record&, bool title);
void write_binary_title_selection(wire::Writer&, const Record&, std::int64_t selected_content);

} // namespace diptrace::detail
