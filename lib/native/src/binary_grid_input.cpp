#include "binary_grid_input.hpp"

#include <array>

namespace diptrace::detail {

void normalize_cell_text(std::u16string& content) {
    const auto last = content.find_last_not_of(u" \n");
    if (last == std::u16string::npos) content.clear();
    else if (const auto end = content.find(u'\n', last + 1); end != std::u16string::npos) content.resize(end);
}

Value grid_cell_position(const Record& cell, const ComputedField& field) {
    const auto cells = cell.parent();
    const auto owner = cells ? cells->parent() : std::nullopt;
    if (!owner) return std::int64_t{0};
    const auto height = owner->child_count("RowHeights") ? owner->child("RowHeights").child_count("pt") : 0;
    if (!height) throw std::invalid_argument("cell has no containing grid rows");
    const auto position = cell.ordinal();
    return static_cast<std::int64_t>(field.name == "Column" ? position / height : position % height);
}

std::u16string BinaryGridInput::text() {
    return unicode_ ? input_.text() : wire::decode_windows_1252(input_.ansi_bytes(3));
}

void BinaryGridInput::check_grid(std::uint32_t columns, std::uint32_t rows,
        std::size_t cell_bytes, std::string_view label) {
    if (std::uint64_t{columns} * rows > input_.remaining() / cell_bytes)
        throw wire::ReadError(input_.position(), std::string(label) + " dimensions exceed remaining data");
}

void BinaryGridInput::axis(std::optional<Node> grid, std::uint32_t count, bool column) {
    if (!grid) {
        (void)input_.take(static_cast<std::size_t>(count) * wire::number_bytes);
        return;
    }
    const auto axis = rows_.append(column ? "ColumnWidths" : "RowHeights", *grid, column ? "ColWidths" : "RowHeights");
    for (; count; --count)
        (void)rows_.append(column ? "ColumnWidth" : "RowHeight", axis, "pt",
            {{column ? "Width" : "Height", input_.number()}});
}

void BinaryGridInput::styled_cell(std::optional<Node> cells, bool title, bool normalize_text) {
    const auto orientation = input_.boolean();
    const auto size = std::int64_t{input_.integer()}, type = std::int64_t{input_.integer()}, align = std::int64_t{input_.integer()};
    const auto color = std::int64_t{input_.color()};
    auto content = text(), font = text();
    const auto x1 = input_.number(), y1 = input_.number(), x2 = input_.number(), y2 = input_.number();
    const auto vector = input_.boolean();
    const auto width = input_.number(), scale = input_.number();
    if (!cells) return;
    if (normalize_text) normalize_cell_text(content);
    std::array<NamedValue, 15> values{{
        {"FOrientation", orientation}, {"FontSize", size}, {"FontType", type}, {"Align", align},
        {"FontColor", color}, {"Text", std::move(content)}, {"FontName", std::move(font)},
        {"VectorFont", vector}, {"FontWidth", width}, {"FontScale", scale}, {"LineSpacing", 1.2}
    }};
    std::size_t used = 11;
    if (title) values[used++] = {"Placement", Tuple{x1, y1, x2, y2}};
    else {
        values[used++] = {"X1", x1};
        values[used++] = {"Y1", y1};
        values[used++] = {"X2", x2};
        values[used++] = {"Y2", y2};
    }
    (void)rows_.append(title ? "TitleField" : "Cell", *cells, title ? "Content" : "Cell",
        std::span<const NamedValue>(values).first(used));
}

void BinaryGridInput::table_cells(std::optional<Node> grid, std::uint32_t columns, std::uint32_t rows) {
    // Two flags, four three-byte scalars, two empty strings and six lengths.
    const std::size_t string_prefix = unicode_ ? 2 : 3;
    check_grid(columns, rows, 2 + 4*3 + 2*string_prefix + 6*wire::number_bytes, "table");
    const auto cells = grid ? std::optional{rows_.append("TableCells", *grid, "Cells")} : std::nullopt;
    for (auto count = std::uint64_t{columns} * rows; count; --count) styled_cell(cells, false, true);
}

void BinaryGridInput::title_block(Node titles, bool pcb) {
    const auto block_type = pcb ? "PcbTitleBlock" : "TitleBlock";
    const auto cell_type = pcb ? "PcbTitleCell" : "TitleCell";
    const auto reference = pcb ? "Field" : "TitleFieldRef";
    const auto grid = rows_.append(block_type, titles, "TitleBlock",
        {{"Name", text()}, {"Width", input_.number()}, {"Height", input_.number()}});
    const auto columns = input_.count("title columns"), rows = input_.count("title rows");
    axis(grid, columns, true);
    axis(grid, rows, false);
    check_grid(columns, rows, 3 + 4, "title grid");
    const auto cells = rows_.append(pcb ? "PcbTitleCells" : "TitleCells", grid, "Cells");
    std::vector<std::pair<Node, std::int64_t>> selections;
    for (auto count = std::uint64_t{columns} * rows; count; --count) {
        const auto field = std::int64_t{input_.integer()};
        const auto cell = rows_.append(cell_type, cells, "Cell",
            {{"Edges", Tuple{input_.boolean(), input_.boolean(), input_.boolean(), input_.boolean()}}});
        if (pcb ? field >= 0 : field != -1) selections.emplace_back(cell, field);
    }
    const auto contents = rows_.append(pcb ? "PcbTitleFields" : "TitleFields", grid, "Contents");
    for (auto count = input_.count("title cell contents"); count; --count) styled_cell(contents, true, !pcb);
    if (selections.empty()) return;
    const auto fields = rows_.children(contents, "Content");
    for (const auto& [cell, key] : selections) {
        if (key >= 0 && static_cast<std::uint64_t>(key) < fields.size())
            rows_.resolve(cell, reference, fields[static_cast<std::size_t>(key)]);
        else
            rows_.update(cell_type, cell, {{reference, UnresolvedReference{{{"Index", key}}}}});
    }
}

} // namespace diptrace::detail
