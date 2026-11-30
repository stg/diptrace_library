#include "xml_grid_input.hpp"
#include "binary_grid_input.hpp"

#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <array>

namespace diptrace::detail {
namespace {
#include "generated/schematic_xml_vocabulary.inc"

constexpr std::string_view alignments[]{"Left", "Center", "Right"};
constexpr std::string_view title_content[]{"Text", "Sheet", "File"};

std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels) {
    const auto value = fields.take(name);
    return value ? value->choice(labels) : 0;
}

std::array<double, 4> bounds(XMLFields& fields, const LengthScale& units) {
    const auto first = units.from_xml({fields.number("X1", 0.), fields.number("Y1", 0.)});
    const auto last = units.from_xml({fields.number("X2", 0.), fields.number("Y2", 0.)});
    return {first.x, first.y, last.x, last.y};
}

double font_size(XMLFields& fields, double fallback = 6.) {
    const auto legacy = fields.number("FontSize", fallback);
    return fields.number("FontSizeFloat", legacy);
}

std::vector<NamedValue> cell_style(XMLFields& fields, std::u16string text, std::int64_t content_kind, const LengthScale& units,
        XmlGridInput::Kind kind, bool current_pcb_fonts) {
    const bool pcb_table = kind == XmlGridInput::Kind::pcb_table;
    const bool title = kind == XmlGridInput::Kind::pcb_title || kind == XmlGridInput::Kind::schematic_title;
    const auto stroke = fields.number("FontWidth", pcb_table ? 0. : -1.);
    const auto width = pcb_table ? xml_font_stroke(stroke, units, current_pcb_fonts) :
        title && stroke >= 0. ? units.to_shared(stroke) : stroke;
    const auto spacing = fields.number("LineSpacing", pcb_table ? 0. : 1.2);
    if (kind != XmlGridInput::Kind::pcb_title) normalize_cell_text(text);
    if (const auto extent = fields.take("TextWidth")) (void)extent->number();
    if (const auto extent = fields.take("TextHeight")) (void)extent->number();
    return {{"FOrientation", false}, {"FontSize", font_size(fields, pcb_table ? 0. : 6.)}, {"FontType", content_kind},
        {"Align", choice(fields, "TextAlign", alignments)}, {"FontColor", pcb_table ? std::int64_t{0} : fields.integer("FontColor", 0)},
        {"Text", std::move(text)}, {"FontName", fields.text("FontName", u"")},
        {"VectorFont", fields.boolean("FontVector", !pcb_table)}, {"FontWidth", width},
        {"FontScale", fields.number("FontScale", pcb_table ? 0. : 1.)},
        {"LineSpacing", pcb_table && !current_pcb_fonts ? units.to_shared(spacing) : spacing},
        {"FontMono", fields.boolean("FontMono", false)}};
}

std::vector<NamedValue> table_style(XMLFields& fields, const LengthScale& units) {
    const auto [x1, y1, x2, y2] = bounds(fields, units);
    const auto angle = fields.number("Orientation", 0.);
    // The public table orientation accepts quarter turns in degrees and
    // existing numeric orientation codes.
    std::int64_t orientation = 0;
    if (angle == 90.) orientation = 1;
    else if (angle == 180.) orientation = 2;
    else if (angle == 270.) orientation = 3;
    else if (angle == 1. || angle == 2. || angle == 3.) orientation = static_cast<std::int64_t>(angle);
    else if (angle != 0.) throw std::invalid_argument("unsupported XML table orientation");
    if (const auto width = fields.take("TextWidth")) (void)width->number();
    if (const auto height = fields.take("TextHeight")) (void)height->number();
    return {{"Enabled", true}, {"Selected", fields.boolean("Selected", false)}, {"Locked", fields.boolean("Locked", false)},
        {"HideBorder", fields.boolean("HideBorder", false)}, {"Layer", std::int64_t{0}},
        {"DefAlign", choice(fields, "TextAlign", alignments)}, {"Orientation", orientation},
        {"DefFontName", fields.text("FontName", u"")}, {"Name", fields.text("Name", u"")},
        {"DefCellWidth", units.to_shared(fields.number("CellWidth", 0.))},
        {"DefCellHeight", units.to_shared(fields.number("CellHeight", 0.))},
        {"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2},
        {"DefVectorFont", fields.boolean("FontVector", true)}, {"DefFontSize", font_size(fields)},
        {"DefFontWidth", fields.number("FontWidth", -1.)}, {"DefFontScale", fields.number("FontScale", 1.)},
        {"DefFontColor", fields.integer("FontColor", 0)}, {"DefLineSpacing", fields.number("LineSpacing", 1.2)},
        {"DefFontMono", fields.boolean("FontMono", false)}};
}

LibraryImport::Node append_table(LibraryImport& rows, LibraryImport::Node collection, const LengthScale& units) {
    XMLFields defaults;
    return rows.append("Table", collection, "Table", table_style(defaults, units));
}

} // namespace

std::span<const std::string_view> xml_title_block_names() { return title_blocks; }

XmlGridInput::XmlGridInput(LibraryImport& rows, const XMLVocabulary& vocabulary,
        const LengthScale& units, Node owner, Kind kind, bool current_pcb_fonts)
    : rows_(rows), vocabulary_(vocabulary), units_(units), kind_(kind),
      title_(kind == Kind::schematic_title || kind == Kind::pcb_title), current_pcb_fonts_(current_pcb_fonts),
      grid_(kind == Kind::schematic_table ? append_table(rows_, owner, units_) : owner),
      columns_(title_ ? rows_.child(grid_, "ColWidths").value() : rows_.append("ColumnWidths", grid_, "ColWidths")),
      heights_(title_ ? rows_.child(grid_, "RowHeights").value() : rows_.append("RowHeights", grid_, "RowHeights")),
      cells_(title_ ? rows_.child(grid_, "Cells").value() : rows_.append("TableCells", grid_, "Cells")),
      contents_(title_ ? rows_.child(grid_, "Contents") : std::nullopt) {}

XmlGridInput::Tag XmlGridInput::child_tag(Tag parent, std::string_view name, xml::Position at) const {
    const auto cell_name = title_ ? "Item" : "Cell";
    switch (parent) {
    case Tag::grid:
        if (name == (title_ ? "ColumnWidths" : "ColWidths")) return Tag::columns;
        if (name == "RowHeights") return Tag::rows;
        if (name == "Cells") return Tag::cells;
        if (title_ && name == "Fields") return Tag::fields;
        return Tag::scalar;
    case Tag::columns: case Tag::rows:
        if (name == "Item") return Tag::extent;
        break;
    case Tag::cells:
        if (name == cell_name) return Tag::column;
        break;
    case Tag::column:
        if (name == cell_name) return Tag::cell;
        break;
    case Tag::fields:
        if (name == "Field") return Tag::field;
        break;
    case Tag::cell: case Tag::field:
        if (name == "TextLines" && (!title_ || parent == Tag::field)) return Tag::lines;
        return Tag::scalar;
    case Tag::lines:
        if (name == "TextLine") return Tag::line;
        break;
    case Tag::extent: case Tag::scalar: case Tag::line: break;
    }
    throw xml::Error(at, "unexpected XML grid element: " + std::string(name));
}

bool XmlGridInput::start_table_section(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    const auto tag = child_tag(Tag::grid, name, at);
    if (tag == Tag::scalar) return false;
    stack_.push_back({tag, std::string(name), XMLFields(attributes, vocabulary_, name, at), at, {}});
    return true;
}

void XmlGridInput::start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    auto tag = Tag::grid;
    if (!stack_.empty()) {
        auto& parent = stack_.back();
        tag = child_tag(parent.tag, name, at);
        if (tag == Tag::columns || tag == Tag::rows || tag == Tag::cells || tag == Tag::fields || tag == Tag::lines)
            parent.fields.claim(name, at);
    }
    if (tag == Tag::column) column_cells_ = 0;
    if (tag == Tag::cell || tag == Tag::field) {
        styled_text_.clear();
        first_line_ = true;
    }
    stack_.push_back({tag, std::string(name), XMLFields(attributes, vocabulary_, name, at), at, {}});
}

void XmlGridInput::end() {
    auto row = std::move(stack_.back());
    stack_.pop_back();
    switch (row.tag) {
    case Tag::grid: finish(row); break;
    case Tag::extent: extent(row); break;
    case Tag::column: cell_columns_.push_back(column_cells_); break;
    case Tag::cell: cell(row); ++column_cells_; break;
    case Tag::field: field(row); break;
    case Tag::line:
        if (!first_line_) styled_text_ += u'\n';
        styled_text_ += unicode::from_utf8(row.text);
        first_line_ = false;
        break;
    case Tag::scalar: {
        auto& parent = stack_.back();
        const auto role = xml_content_role(vocabulary_, parent.name, row.name);
        parent.fields.insert(std::move(row.name), std::move(row.text), role, row.at);
        break;
    }
    case Tag::columns: case Tag::rows: case Tag::cells: case Tag::fields: case Tag::lines: break;
    }
    row.fields.finish();
}

void XmlGridInput::text(std::string_view text, xml::Position at) {
    auto& row = stack_.back();
    if (row.tag == Tag::scalar || row.tag == Tag::extent || row.tag == Tag::line) row.text += text;
    else if (text.find_first_not_of(" \r\n\t") != text.npos) throw xml::Error(at, "unexpected XML grid text");
}

void XmlGridInput::extent(const Frame& row) {
    const auto width = stack_.back().tag == Tag::columns;
    const auto size = units_.to_shared(XMLValue(row.text, XMLRole::number, row.at).number());
    (void)rows_.append(width ? "ColumnWidth" : "RowHeight", width ? columns_ : heights_, "pt", {{width ? "Width" : "Height", size}});
    ++(width ? width_count_ : height_count_);
}

void XmlGridInput::cell(Frame& row) {
    auto& fields = row.fields;
    if (title_) {
        const bool pcb = kind_ == Kind::pcb_title;
        const auto node = rows_.append(pcb ? "PcbTitleCell" : "TitleCell", cells_, "Cell", {{"Edges", Tuple{fields.boolean("TopLine", false),
            fields.boolean("BottomLine", false), fields.boolean("LeftLine", false), fields.boolean("RightLine", false)}}});
        const auto key = fields.integer("FieldId", -1);
        if (pcb ? key >= 0 : key != -1) pending_.push_back({node, key, row.at});
    } else {
        const auto [x1, y1, x2, y2] = bounds(fields, units_);
        auto values = cell_style(fields, std::move(styled_text_), 0, units_, kind_, current_pcb_fonts_);
        values.insert(values.end(), {{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}});
        (void)rows_.append("Cell", cells_, "Cell", values);
    }
}

void XmlGridInput::field(Frame& row) {
    auto& fields = row.fields;
    const auto key = fields.integer("Id", static_cast<std::int64_t>(field_keys_.size()));
    if (field_keys_.contains(key)) throw xml::Error(row.at, "duplicate XML title field Id");
    const auto [x1, y1, x2, y2] = bounds(fields, units_);
    auto values = cell_style(fields, std::move(styled_text_), choice(fields, "TextShow", title_content), units_, kind_, current_pcb_fonts_);
    values.push_back({"Placement", Tuple{x1, y1, x2, y2}});
    field_keys_.emplace(key, rows_.append("TitleField", *contents_, "Content", values));
}

void XmlGridInput::check_shape(xml::Position at) const {
    if (cell_columns_.size() != width_count_ || std::ranges::any_of(cell_columns_, [&](const auto size) { return size != height_count_; }))
        throw xml::Error(at, "XML grid cells do not match the declared rows and columns");
}

void XmlGridInput::finish(Frame& row) {
    check_shape(row.at);
    auto& fields = row.fields;
    if (title_) {
        const bool pcb = kind_ == Kind::pcb_title;
        for (const auto& reference : pending_) {
            if (reference.key < 0) rows_.update("TitleCell", reference.cell,
                {{"TitleFieldRef", UnresolvedReference{{{"Index", reference.key}}}}});
            else if (const auto target = field_keys_.find(reference.key); target != field_keys_.end())
                rows_.resolve(reference.cell, pcb ? "Field" : "TitleFieldRef", target->second);
            else throw xml::Error(reference.at, "unresolved XML title field Id");
        }
        rows_.update(pcb ? "PcbTitleBlock" : "TitleBlock", grid_, {{"Name", fields.text("Name", u"")},
            {"Width", units_.to_shared(fields.number("Width", 0.))}, {"Height", units_.to_shared(fields.number("Height", 0.))}});
    } else {
        (void)fields.integer("Id", 0); // Public table IDs carry no independent model identity.
        location_ = TableLocation{grid_, fields.integer("Sheet", 0), fields.integer("Group", -1), row.at};
        rows_.update("Table", grid_, table_style(fields, units_));
    }
}

} // namespace diptrace::detail
