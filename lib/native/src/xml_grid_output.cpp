#include "xml_grid_output.hpp"

#include "binary_grid_input.hpp"
#include "xml_footprint_output.hpp"
#include "xml_grid_input.hpp"

#include <diptrace/detail/numeric.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {

std::vector<Record> grid_rows(const Record& owner, std::string_view collection, std::string_view kind) {
    return owner.valid() && owner.child_count(collection) ? owner.child(collection).children(kind) : std::vector<Record>{};
}

void text(xml::Writer& out, std::string_view name, std::u16string_view value) {
    out.begin(name);
    out.text(value);
    out.end();
}

double real(const Value& value) {
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    return std::get<double>(value);
}

bool has_title_data(const Record& grid) {
    return !grid.text("Name").empty() || grid.number("Width") != 0. || grid.number("Height") != 0.
        || std::ranges::any_of(grid.children(), [](const Record& section) { return section.child_count() != 0; });
}

void title_field(xml::Writer& out, const LengthScale& units, const Record& row, bool pcb, bool current,
                 const ExportNotices& notices) {
    constexpr std::string_view content[]{"Text", "Sheet", "File"}, alignments[]{"Left", "Center", "Right"};
    out.begin("Field");
    out.attribute("Id", row.ordinal());
    out.attribute("TextShow", xml_label(row.integer("FontType"), content));
    out.attribute("TextAlign", xml_label(row.integer("Align"), alignments));
    const auto bounds = std::get<Tuple>(row.get("Placement"));
    const auto first = units.xml_point({real(bounds[0]), real(bounds[1])});
    const auto last = units.xml_point({real(bounds[2]), real(bounds[3])});
    out.attribute("X1", first.x); out.attribute("Y1", first.y);
    out.attribute("X2", last.x); out.attribute("Y2", last.y);
    out.attribute("FontVector", row.boolean("VectorFont"));
    const auto width = row.number("FontWidth");
    out.attribute("FontWidth", width < 0. ? width : units.from_shared(width));
    out.attribute("FontScale", row.number("FontScale"));
    const auto color = row.integer("FontColor");
    if (!pcb || current) out.attribute("FontColor", color);
    else if (color) notices.add("title-font-color", "Destination omits separate title text colors.", row,
        "The title field keeps its content and other style settings.");
    out.attribute("LineSpacing", row.number("LineSpacing"));
    const auto size = row.number("FontSize"), rounded = round_integral(size);
    const auto mono = optional_boolean(row, "FontMono", false);
    out.attribute("FontSize", rounded);
    if (current) {
        out.attribute("FontSizeFloat", size);
        if (pcb || mono) out.attribute("FontMono", mono);
    } else {
        if (size != rounded) notices.add("fractional-font-size", "Destination stores an integral title font size.", row,
            "The current size remains available in the model.");
        if (mono) notices.add("monospaced-font", "Destination omits the monospaced title font choice.", row,
            "The current font choice remains available in the model.");
    }
    if (pcb && optional_boolean(row, "FOrientation", false))
        notices.add("title-text-orientation", "Destination omits the independent title text orientation flag.", row,
            "The title field keeps its text and placement bounds.");
    text(out, "FontName", row.text("FontName"));
    write_xml_cell_text(out, row);
    out.end();
}

} // namespace

XmlGridOutput::XmlGridOutput(const Record& grid)
    : columns_(grid_rows(grid, "ColWidths", "pt")), heights_(grid_rows(grid, "RowHeights", "pt")),
      cells_(grid_rows(grid, "Cells", "Cell")) {
    if (heights_.empty() ? !cells_.empty() : cells_.size() % heights_.size() != 0 || cells_.size() / heights_.size() != columns_.size())
        throw std::invalid_argument("XML grid cells must form the declared rectangle at " + grid.path());
}

void XmlGridOutput::axes(xml::Writer& out, const LengthScale& units, bool title) const {
    const auto extents = [&](std::span<const Record> entries, std::string_view name, std::string_view property) {
        if (entries.empty()) return;
        out.begin(name);
        for (const auto& row : entries) {
            out.begin("Item");
            out.number_text(units.from_shared(row.number(property)));
            out.end();
        }
        out.end();
    };
    extents(columns_, title ? "ColumnWidths" : "ColWidths", "Width");
    extents(heights_, "RowHeights", "Height");
}

void write_xml_cell_text(xml::Writer& out, const Record& row) {
    auto value = row.text("Text");
    normalize_cell_text(value);
    if (value.empty()) return;
    out.begin("TextLines");
    std::u16string_view lines{value};
    for (;;) {
        const auto split = lines.find(u'\n');
        text(out, "TextLine", lines.substr(0, split));
        if (split == lines.npos) break;
        lines.remove_prefix(split + 1);
    }
    out.end();
}

void write_xml_title_blocks(xml::Writer& out, const LengthScale& units, const Record& sheet, bool pcb, bool current,
                            const ExportNotices& notices) {
    for (const auto& grid : grid_rows(sheet, "TitleBlocks", "TitleBlock")) {
        if (!has_title_data(grid)) continue;
        const auto names = xml_title_block_names();
        if (grid.ordinal() >= names.size()) throw std::invalid_argument("unknown XML title block position at " + grid.path());
        const XmlGridOutput layout(grid);
        out.begin(names[grid.ordinal()]);
        out.attribute("Width", units.from_shared(grid.number("Width")));
        out.attribute("Height", units.from_shared(grid.number("Height")));
        text(out, "Name", grid.text("Name"));
        layout.axes(out, units, true);
        layout.cells(out, "Item", [&](const Record& cell) {
            const auto field_id = cell.integer("FieldId");
            if (field_id >= 0 && !cell.target(pcb ? "Field" : "TitleFieldRef"))
                throw ReferenceError("XML title cell references an unavailable field at " + cell.path());
            out.attribute("FieldId", field_id);
            const auto values = std::get<Tuple>(cell.get("Edges"));
            constexpr std::string_view edges[]{"TopLine", "BottomLine", "LeftLine", "RightLine"};
            for (std::size_t edge = 0; edge < std::size(edges); ++edge) out.attribute(edges[edge], std::get<bool>(values[edge]));
        });
        if (const auto fields = grid_rows(grid, "Contents", "Content"); !fields.empty()) {
            out.begin("Fields");
            for (const auto& row : fields) title_field(out, units, row, pcb, current, notices);
            out.end();
        }
        out.end();
    }
}

} // namespace diptrace::detail
