#include "schematic_xml_encoder.hpp"
#include "schematic_angles.hpp"
#include "xml_footprint_output.hpp"

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {
constexpr std::string_view types[]{"None", "Line", "Arc", "Arrow", "Rectangle", "FillRect",
    "Obround", "FillObround", "Polyline", "Polygon", "Text", "Picture"};
constexpr std::string_view horizontal[]{"Center", "Right", "Left"}, vertical[]{"Center", "Bottom", "Top"};
}

void SchematicXmlEncoder::drawings() {
    const auto shapes = records_.children(design_, "Shapes", "Shape");
    if (shapes.empty()) return;
    out_.begin("Shapes");
    for (const auto& row : shapes) drawing(row);
    out_.end();
}

void SchematicXmlEncoder::drawing(const Record& row) {
    const auto type = row.integer("Type");
    const bool text = type == 10, picture = type == 11;
    out_.begin("Shape");
    out_.attribute("Id", keys_.ordinal(row));
    out_.attribute("Type", xml_label(type, types));
    location(row, true);
    flag(row, "Selected");
    flag(row, "Locked");
    if (text || picture) {
        const auto angle = row.number("TextAngle");
        const auto projected = static_cast<double>(quarter_turns(angle, 2. * std::numbers::pi)) * (std::numbers::pi / 2.);
        out_.attribute("Angle", projected);
        if (angle != projected) notices_.add("schematic-angle-normalization", "DCHXML schematic drawing angles use quarter turns.",
            row, "The current angle remains editable.", Severity::info);
        out_.attribute("HorzAlign", xml_label(row.integer("TextHorz"), horizontal, horizontal[2]));
        out_.attribute("VertAlign", xml_label(row.integer("TextVert"), vertical, vertical[2]));
    } else {
        if (const auto width = row.number("PenWidth"); width > -1.) out_.attribute("LineWidth", units_.from_shared(width));
        const auto color = row.integer("Color");
        out_.attribute("Color", color);
        if ((type == 5 || type == 7) && row.integer("BrushColor") != color)
            notices_.add("sheet-drawing-fill-color", "DCHXML omits the separate fill color.", row,
                "The stored fill color remains editable in the source document.");
    }
    if (text) {
        const auto net = output_key(keys_.nets, row.get("NetLabelTarget"));
        const auto bus = output_key(keys_.buses, row.get("BusLabelTarget"));
        if (net >= 0) out_.attribute("NetId", net);
        if (bus >= 0) out_.attribute("BusId", bus);
        out_.attribute("TextAlign", xml_label(row.integer("TextAlign"), horizontal, horizontal[2]));
        out_.attribute("FontVector", row.boolean("VectorFont"));
        out_.attribute("FontWidth", row.number("FontWidth"));
        out_.attribute("FontScale", row.number("FontScale"));
        out_.attribute("FontColor", row.integer("FontColor"));
        out_.attribute("LineSpacing", row.number("LineSpacing"));
        font_size(row, row.number("FontSize"), optional_boolean(row, "FontMono", false), "FontSize", true);
    }
    if (picture) {
        out_.attribute("PictureWidth", units_.from_shared(row.number("Picture_Width")));
        out_.attribute("PictureHeight", units_.from_shared(row.number("Picture_Height")));
        out_.attribute("PictureTransparent", row.number("Picture_Transparent"));
        out_.attribute("PictureProportions", row.boolean("Picture_Proportions"));
        const auto flipped = optional_boolean(row, "PictureFlipped", false);
        if (version_ >= 52) out_.attribute("PictureFlipped", flipped);
        else if (flipped) notices_.add("picture-flipped", "This DCHXML revision omits picture flip.", row,
            "The current orientation remains available in the model.");
    }
    const auto points = schematic_children(row, "Points_New", "pt");
    if (!points.empty()) {
        out_.begin("Points");
        for (const auto& vertex : points) {
            out_.begin("Point");
            point(vertex.number("X"), vertex.number("Y"));
            out_.end();
        }
        out_.end();
    }
    if (text) {
        field("FontName", row.text("FontName"));
        const auto lines = schematic_children(row, "TextLine", "pt");
        if (!lines.empty()) {
            out_.begin("TextLines");
            for (const auto& line : lines) field("TextLine", line.text("Text"));
            out_.end();
        }
    } else if (notices_.enabled() && std::ranges::any_of(schematic_children(row, "TextLine", "pt"),
            [](const Record& line) { return !line.text("Text").empty(); })) {
        notices_.add("non-text-drawing-content", "DCHXML omits stored text on a non-text sheet drawing.", row,
            "DCH and ASC can retain the stored text.");
    }
    if (picture) {
        auto actual = row.text("Picture_File");
        auto variable = row.text("Picture_File_Variable");
        const auto index = optional_integer(row, "BitmapIndex", -1);
        if (index >= 0 && actual.empty() && variable.empty()) {
            if (static_cast<std::uint64_t>(index) < options_.legacy_picture_files.size())
                actual = options_.legacy_picture_files[static_cast<std::size_t>(index)];
            if (actual.empty()) notices_.add("unresolved-picture-reference",
                "DCHXML leaves an unavailable picture source unassigned.", row,
                "The companion index remains available in the model.");
        }
        path("PictureFile", std::move(actual), std::move(variable));
    }
    out_.end();
}

} // namespace diptrace::detail
