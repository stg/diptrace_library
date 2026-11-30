#include "binary_grid_output.hpp"

#include <diptrace/detail/numeric.hpp>
#include <diptrace/value.hpp>

namespace diptrace::detail {
namespace {
void write_integer(wire::Writer& out, std::int64_t value) {
    if (value < -1'000'000 || value > 1'000'000)
        throw std::invalid_argument("binary grid integer exceeds its wire range");
    out.integer(static_cast<std::int32_t>(value));
}
} // namespace

void write_binary_grid_axes(wire::Writer& out, const BinaryGridRecords& grid, bool title) {
    const auto columns = grid.columns.size(), rows = grid.rows.size(), cells = grid.cells.size();
    if (rows ? cells % rows || cells / rows != columns : cells != 0)
        throw std::invalid_argument("binary grid cells must fill a rectangle");
    if (columns > 1'000'000 || rows > 1'000'000)
        throw std::length_error("binary grid dimensions exceed their wire range");
    out.integer(static_cast<std::int32_t>(columns));
    if (title) out.integer(static_cast<std::int32_t>(rows));
    for (const auto& column : grid.columns) out.number(column.number("Width"));
    if (!title) out.integer(static_cast<std::int32_t>(rows));
    for (const auto& row : grid.rows) out.number(row.number("Height"));
}

void write_binary_grid_text(wire::Writer& out, const Record& cell, bool title) {
    out.boolean(cell.boolean("FOrientation"));
    const auto size = round_integral(cell.number("FontSize"));
    if (size < -1'000'000. || size > 1'000'000.)
        throw std::invalid_argument("binary grid font size exceeds its wire range");
    out.integer(static_cast<std::int32_t>(size));
    write_integer(out, cell.integer("FontType"));
    write_integer(out, cell.integer("Align"));
    const auto color = cell.integer("FontColor");
    if (color < 0 || color > 0xffffff) throw std::invalid_argument("binary grid color exceeds its RGB range");
    out.color(static_cast<std::uint32_t>(color));
    out.text(cell.text("Text"));
    out.text(cell.text("FontName"));
    if (title) {
        const auto placement = std::get<Tuple>(cell.get("Placement"));
        for (const auto& value : placement) {
            if (const auto* number = std::get_if<double>(&value)) out.number(*number);
            else out.number(static_cast<double>(std::get<std::int64_t>(value)));
        }
    } else {
        for (const auto* field : {"X1", "Y1", "X2", "Y2"}) out.number(cell.number(field));
    }
    out.boolean(cell.boolean("VectorFont"));
    out.number(cell.number("FontWidth"));
    out.number(cell.number("FontScale"));
}

void write_binary_title_selection(wire::Writer& out, const Record& cell, std::int64_t selected_content) {
    write_integer(out, selected_content);
    const auto edges = std::get<Tuple>(cell.get("Edges"));
    for (const auto& value : edges) out.boolean(std::get<bool>(value));
}

} // namespace diptrace::detail
