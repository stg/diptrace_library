#include "schematic_xml_drawings.hpp"
#include "schematic_schema.hpp"

#include <diptrace/unicode.hpp>

namespace diptrace::detail {
namespace {
constexpr std::string_view types[]{"None", "Line", "Arc", "Arrow", "Rectangle", "FillRect",
    "Obround", "FillObround", "Polyline", "Polygon", "Text", "Picture"};
constexpr std::string_view horizontal[]{"Center", "Right", "Left"}, vertical[]{"Center", "Bottom", "Top"};

std::int64_t alignment(XMLFields& fields, std::string_view field, std::span<const std::string_view> labels) {
    if (const auto value = fields.take(field)) return value->choice(labels, labels.back());
    return 0;
}
}

SchematicXmlDrawings::SchematicXmlDrawings(LibraryImport& rows, const LengthScale& units,
        Node drawing_collection, SchematicXmlTopology& topology)
    : rows_(rows), units_(units), collection_(drawing_collection), topology_(topology) {}

void SchematicXmlDrawings::open() {
    static const auto initial = default_schematic_sheet_drawing();
    const auto row = rows_.append_tree(initial, collection_, "Shape");
    current_.emplace(Drawing{row, rows_.child(row, "Points_New").value(), rows_.child(row, "TextLine").value()});
}

void SchematicXmlDrawings::close(XMLFields& fields, xml::Position at) {
    (void)fields.integer("Id", 0);
    const auto type = fields.take("Type");
    const auto kind = type ? type->choice(types) : std::int64_t{0};
    const auto legacy_size = fields.integer("FontSize", 6);
    const auto stroke = fields.take("LineWidth");
    const auto color = fields.integer("Color", 0);
    if (const auto extent = fields.take("TextWidth")) (void)extent->number();
    if (const auto extent = fields.take("TextHeight")) (void)extent->number();
    const auto row = current_->row;
    rows_.update("SheetDrawing", row, {{"Type", kind}, {"Selected", fields.boolean("Selected", false)},
        {"Locked", fields.boolean("Locked", false)}, {"FontSize", fields.number("FontSizeFloat", static_cast<double>(legacy_size))},
        {"FontColor", fields.integer("FontColor", 0)}, {"Color", color}, {"BrushColor", color},
        {"PenWidth", stroke ? units_.to_shared(stroke->number()) : -1.}, {"FontName", fields.text("FontName", u"")},
        {"VectorFont", fields.boolean("FontVector", true)}, {"FontWidth", fields.number("FontWidth", -1.)},
        {"FontScale", fields.number("FontScale", 1.)}, {"FontMono", fields.boolean("FontMono", false)},
        {"TextAngle", fields.number("Angle", 0.)}, {"LineSpacing", fields.number("LineSpacing", 1.2)},
        {"TextHorz", alignment(fields, "HorzAlign", horizontal)}, {"TextVert", alignment(fields, "VertAlign", vertical)},
        {"TextAlign", alignment(fields, "TextAlign", horizontal)},
        {"Picture_Width", units_.to_shared(fields.number("PictureWidth", 0.))},
        {"Picture_Height", units_.to_shared(fields.number("PictureHeight", 0.))},
        {"Picture_Transparent", fields.number("PictureTransparent", 0.)},
        {"Picture_Proportions", fields.boolean("PictureProportions", false)},
        {"PictureFlipped", fields.boolean("PictureFlipped", false)}});
    topology_.sheet_drawing(row, kind, fields, at);
    if (kind == 10) {
        const auto points = rows_.children(current_->points, "pt");
        if (points.size() > 1) {
            rows_.assembler().erase_closed_subtrees(std::span{points}.subspan(1));
            ++normalized_;
        }
    }
    current_.reset();
}

void SchematicXmlDrawings::point(XMLFields& fields) {
    const auto p = units_.from_xml({fields.required("X").number(), fields.required("Y").number()});
    (void)rows_.append("Point", current_->points, "pt", {{"X", p.x}, {"Y", p.y}});
}

void SchematicXmlDrawings::text_line(std::string_view value) {
    (void)rows_.append("TextLine", current_->lines, "pt", {{"Text", unicode::from_utf8(value)}});
}

void SchematicXmlDrawings::picture_path(XMLFields& fields) {
    const auto path = fields.text("Path", u"");
    rows_.update("SheetDrawing", current_->row, {{"Picture_File", path}, {"Picture_File_Variable", fields.text("Var", path)}});
}

void SchematicXmlDrawings::report(const Diagnostics& diagnostics) const {
    if (normalized_ && diagnostics.report)
        diagnostics.report->notices.push_back({"sheet-text-anchor", "dchxml",
            "Removed redundant bounding points from " + std::to_string(normalized_) + " sheet text drawings.", {},
            "Text bounds are calculated from the retained anchor, angle and font settings.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
