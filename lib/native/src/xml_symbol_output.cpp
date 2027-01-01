#include "xml_footprint_output.hpp"
#include "pcb_xml_vocabulary.hpp"

#include <diptrace/detail/numeric.hpp>

#include <iterator>

namespace diptrace::detail {
namespace {
#include "generated/symbol_xml_vocabulary.inc"
namespace alignments {
#include "generated/physical_xml_vocabulary.inc"
}
} // namespace

void XmlFootprintOutput::optional_text(const Record& owner, std::string_view name, std::string_view property) {
    const auto key = property.empty() ? name : property;
    if (!owner.has(key)) return;
    const auto value = owner.text(key);
    if (!value.empty()) field(name, value);
}

void XmlFootprintOutput::symbol_pin(const Record& row, geometry::Point center, std::int64_t pad, std::int64_t group,
                                    std::u16string_view name, std::optional<std::size_t> key) {
    out.begin("Pin");
    if (key) out.attribute("Id", static_cast<std::int64_t>(*key));
    point({row.number("X") - center.x, row.number("Y") - center.y});
    attr(row, "Locked");
    out.attribute("Type", xml_label(row.integer("Type"), pin_types));
    out.attribute("ElectricType", xml_label(row.integer("ElectricType"), electric_types));
    const auto orientation = row.integer("Orientation");
    out.attribute("Orientation", orientation >= 0 && orientation <= 3 ? orientation * 90 : orientation);
    out.attribute("PadId", pad);
    out.attribute("Length", scale.from_shared(row.number("Length")));
    attr(row, "ShowName");
    point({row.number("PinNumXShift"), row.number("PinNumYShift")}, "NumXShift", "NumYShift");
    point({row.number("PinNameXShift"), row.number("PinNameYShift")}, "NameXShift", "NameYShift");
    const auto delay = optional_number(row, "SignalDelay", 0);
    const bool omit_zero_delay = pcb_ && (profile.version == "4.3.0.5" || profile.version == "4.9.5.0");
    if (!omit_zero_delay || delay != 0.) out.attribute("SignalDelay", delay);
    attr(row, "NumOrientation", "PinNumRotate");
    attr(row, "NameOrientation", "PinNameRotate");
    if (group >= 0) out.attribute("Group", group);
    optional_text(row, "SpiceSignal", "ModelSig");
    if (!name.empty()) field("Name", name);
    optional_text(row, "PadNumber", "StringNumber");
    out.begin("NameFont");
    const auto size = row.number("NameFontSize");
    const auto mono = optional_boolean(row, "NameFontMono", false);
    font_size(size, mono, "Size");
    out.attribute("Width", stroke(row.number("NameFontWidth")));
    attr(row, "Scale", "NameFontScale");
    out.end();
    out.end();
    if (!profile.current_fields && size != round_integral(size))
        notices.add("fractional-font-size", "Destination pin font sizes are rounded to integral values.", row,
            "the source fractional size remains editable");
    if (!profile.current_fields && mono)
        notices.add("monospaced-font", "Destination omits monospaced pin font selection.", row,
            "the source font choice remains editable");
}

void XmlFootprintOutput::symbol_drawing(const Record& shape, geometry::Point center, std::int64_t group,
                                        std::optional<std::size_t> key) {
    const auto type = shape.integer("Type");
    const bool text = type == 10;
    out.begin("Shape");
    if (key) out.attribute("Id", static_cast<std::int64_t>(*key));
    out.attribute("Type", xml_label(type, drawing_types));
    if (!key || !profile.current_fields || optional_boolean(shape, "Locked", false)) attr(shape, "Locked");
    if (text) {
        out.attribute("FontVector", optional_boolean(shape, "VectorFont", true));
        font_size(optional_number(shape, "FontSize", 6), optional_boolean(shape, "FontMono", false));
        out.attribute("FontWidth", stroke(optional_number(shape, "FontWidth", -1)));
        out.attribute("FontScale", optional_number(shape, "FontScale", 1));
        out.attribute("FontColor", optional_integer(shape, "FontColor", 0));
        out.attribute("LineSpacing", optional_number(shape, "LineSpacing", 1.2));
        out.attribute("TextShow", xml_label(shape.integer("FontType"), text_show));
        if (shape.has("FontName") && !shape.text("FontName").empty()) attr(shape, "FontName");
        out.attribute("Angle", optional_number(shape, "TextAngle", 0));
        out.attribute("HorzAlign", xml_label(optional_integer(shape, "TextHorz", 0), alignments::horz, alignments::horz[2]));
        out.attribute("VertAlign", xml_label(optional_integer(shape, "TextVert", 0), alignments::vert, alignments::vert[2]));
        out.attribute("TextAlign", xml_label(optional_integer(shape, "TextAlign", 0), alignments::horz, alignments::horz[2]));
        report_font_projection(notices, shape, profile.current_fields, profile.current_fields);
    } else out.attribute("LineWidth", scale.from_shared(optional_number(shape, "PenWidth", .3)));
    if (group >= 0) out.attribute("Group", group);
    if (shape.child_count("TextLine")) {
        const auto lines = shape.child("TextLine").children("pt");
        if (text && !lines.empty()) {
            out.begin("Lines");
            for (const auto& line : lines) field(line, "Item", "Text");
            out.end();
        } else if (!lines.empty()) {
            omitted_drawing_lines(shape, lines, type > 0 && type < std::ssize(drawing_types));
        }
    }
    if (shape.child_count("Points_New")) {
        const auto points = shape.child("Points_New").children("pt");
        if (!points.empty()) {
            const auto element = pcb_ ? pcb_xml_labels::drawing_vertex_element(profile.version) : (key ? "Point" : "Item");
            out.begin("Points");
            for (const auto& p : points) {
                out.begin(element);
                point({p.number("X") - center.x, p.number("Y") - center.y});
                out.end();
            }
            out.end();
        }
    }
    out.end();
}

void XmlFootprintOutput::symbol_simulation(const Record& part) {
    out.begin("SpiceModel");
    out.attribute("Type", xml_label(part.integer("ModelType"), spice_types));
    optional_text(part, "Model", "ModelString");
    if (part.child_count("ModelBody")) {
        const auto details = part.child("ModelBody").children("Line");
        if (!details.empty()) {
            out.begin("Details");
            for (const auto& line : details) field(line, "Item", "Text");
            out.end();
        }
    }
    out.end();
}

} // namespace diptrace::detail
