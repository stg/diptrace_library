#include "schematic_asc_encoder.hpp"
#include "schematic_angles.hpp"

#include <diptrace/detail/text_model.hpp>

#include <numbers>

namespace diptrace::detail {

void SchematicAscEncoder::point(double x, double y) {
    begin("pt");
    real(x);
    real(y);
    out.end();
}

void SchematicAscEncoder::point_rows(std::string_view name, const Record& points) {
    begin(name);
    for (const auto& position : points.children("pt")) point(position.number("X"), position.number("Y"));
    out.end();
}

const text::Layout& SchematicAscEncoder::text_layout() const {
    static const text::Layout default_layout;
    return options_.text_layout ? *options_.text_layout : default_layout;
}

void SchematicAscEncoder::compatibility_box(const geometry::Bounds& bounds) {
    begin("Points");
    point(bounds.left, bounds.top);
    point(bounds.right, bounds.bottom);
    out.end();
}

void SchematicAscEncoder::compatibility_points(const Record& drawing, const Record& points, double angle,
                                               const text::Style* style) {
    if (drawing.integer("Type") != 10) {
        point_rows("Points", points);
        return;
    }
    // ASC has no monospaced selection. Measure the font choice the receiver gets.
    const auto family = style ? std::u16string{} : drawing.text("FontName");
    const auto projected = style ? *style : library_text_style(drawing, family, true, false);
    compatibility_box(drawing_text_bounds(drawing, text_layout(), text::DrawingKind::symbol, false, &projected, angle));
}

void SchematicAscEncoder::drawing_lines(const Record& lines, bool receiver_normalizes) {
    begin("TextLine");
    for (const auto& line : lines.children("pt")) {
        begin("pt");
        auto content = line.text("Text");
        if (receiver_normalizes) receiver_text(std::move(content), line);
        else text_value(std::move(content), line);
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::sheet_drawings(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("Shapes");
    for (const auto& drawing : records_.children(owner, "Shapes", "Shape")) {
        const auto type = drawing.integer("Type");
        const auto angle = drawing.number("TextAngle");
        const auto turns = quarter_turns(angle, 2. * std::numbers::pi);
        const auto saved_angle = static_cast<double>(turns) * (std::numbers::pi / 2.);
        const auto points = drawing.child("Points_New");
        const auto lines = drawing.child("TextLine");
        if (angle != saved_angle)
            notices.add("schematic-angle-normalization", "Sheet drawing angles use quarter turns in ASC output.", drawing,
                        "The model retains its authored angle.", Severity::info);
        report_font_projection(notices, drawing, true, false);
        if (optional_boolean(drawing, "PictureFlipped", false))
            notices.add("picture-flipped", "ASC omits the drawing picture-flip setting.", drawing,
                        "The source orientation remains unchanged.");

        auto picture = drawing.text("Picture_File");
        const auto variable = drawing.text("Picture_File_Variable");
        auto bitmap = drawing.integer("BitmapIndex");
        if (type == 11 && bitmap >= 0) {
            if (!picture.empty() || !variable.empty()) bitmap = -1;
            else if (static_cast<std::uint64_t>(bitmap) < options_.legacy_picture_files.size()) {
                const auto& filename = options_.legacy_picture_files[static_cast<std::size_t>(bitmap)];
                if (!filename.empty()) { picture = filename; bitmap = -1; }
            }
            if (bitmap >= 0)
                notices.add("unresolved-picture-reference", "ASC retains an unresolved bitmap index.", drawing,
                            "Supply a picture file or an explicit table of legacy picture filenames.");
        }
        const auto saved_variable = variable_path(variable, picture, drawing.boolean("Enabled"));

        out.begin("Shape");
        fields(drawing, {"Enabled", "Selected"});
        value("Orientation", turns, drawing);
        fields(drawing, {"Type", "FontSize", "FontColor", "Color", "BrushColor", "FontType"});
        value("Page", output_ordinal(drawing, "Sheet", "Page", page_count_, "ASC"), drawing);
        value("Group", output_key(keys.groups, drawing.get("GroupRef")), drawing);
        field(drawing, "PenWidth");
        field(drawing, "FontName");
        value("Name", lines.child_count("pt") ? lines.child("pt").text("Text") : std::u16string{}, drawing);
        value("BitmapIndex", bitmap, drawing);
        compatibility_points(drawing, points, saved_angle);
        value("RelatedNet", output_key(keys.nets, drawing.get("NetLabelTarget"), "Index", drawing.integer("RelatedNet")), drawing);
        value("RelatedBus", output_key(keys.buses, drawing.get("BusLabelTarget"), "Index", drawing.integer("RelatedBus")), drawing);
        fields(drawing, {"Locked", "VectorFont", "FontWidth", "FontScale", "Picture_Width", "Picture_Height", "Picture_Transparent"});
        value("Picture_File", picture, drawing);
        value("Picture_File_Variable", saved_variable, drawing);
        fields(drawing, {"Picture_Proportions", "TextHorz", "TextVert", "TextAlign"});
        value("TextAngle", saved_angle, drawing);
        field(drawing, "LineSpacing");
        drawing_lines(lines, type == 10);
        point_rows("Points_New", points);
        out.end();
    }
    out.end();
}

} // namespace diptrace::detail
