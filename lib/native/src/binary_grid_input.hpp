#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

void normalize_cell_text(std::u16string& content);
Value grid_cell_position(const Record& cell, const ComputedField& field);
inline constexpr std::size_t title_block_count = 6;

// Binary title and documentation grids share their column-major bodies.
class BinaryGridInput {
public:
    using Node = LibraryImport::Node;
    BinaryGridInput(wire::Reader& input, LibraryImport& rows, bool unicode)
        : input_(input), rows_(rows), unicode_(unicode) {}
    void axis(std::optional<Node> grid, std::uint32_t count, bool column);
    void table_cells(std::optional<Node> grid, std::uint32_t columns, std::uint32_t rows);
    void title_block(Node titles, bool pcb);

private:
    wire::Reader& input_;
    LibraryImport& rows_;
    bool unicode_;
    std::u16string text();
    void styled_cell(std::optional<Node> cells, bool title, bool normalize_text);
    void check_grid(std::uint32_t columns, std::uint32_t rows, std::size_t cell_bytes, std::string_view label);
};

} // namespace diptrace::detail
