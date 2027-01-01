#include "pcb_xml_encoder.hpp"
#include "pcb_graphic_geometry.hpp"
#include "pcb_import.hpp"
#include "pcb_xml_vocabulary.hpp"
#include "xml_footprint_output.hpp"

namespace diptrace::detail {
namespace {

geometry::Point location(const Record& point) {
    return {point.number("X"), point.number("Y")};
}

} // namespace

void PcbXmlEncoder::graphic_points(std::span<const Record> points, std::string_view element, bool bounding_box) {
    out_.begin("Points");
    const auto emit = [&](geometry::Point point) {
        const auto xy = units_.xml_point(point);
        out_.begin(element);
        out_.attribute("X", xy.x);
        out_.attribute("Y", xy.y);
        out_.end();
    };
    if (bounding_box && points.size() == 2) {
        for (const auto corner : ordered_box(location(points.front()), location(points.back()))) emit(corner);
    } else {
        for (const auto& point : points) emit(location(point));
    }
    out_.end();
}

void PcbXmlEncoder::drawings() {
    using namespace pcb_xml_labels;
    const auto drawings = pcb_children(board_, "Shapes", "Shape");
    if (drawings.empty() && !writes_empty_board_sections()) return;
    out_.begin("Shapes");
    for (const auto& drawing : drawings) {
        if (!optional_boolean(drawing, "Enabled", false))
            throw std::invalid_argument("DIPXML requires an active board drawing at " + drawing.path());
        const auto layer = optional_integer(drawing, "Layer", 0);
        if ((layer == copper_drawing_layer || layer == custom_drawing_layer) && !drawing.target("LayerTarget"))
            throw ReferenceError("DIPXML requires the board drawing's copper or custom layer at " + drawing.path());
        const auto kind = optional_integer(drawing, "Type", 0);
        const auto points = pcb_children(drawing, "Points", "pt");
        if (degenerate_pcb_drawing(kind, points.size(), [&](std::size_t i) { return location(points[i]); }))
            throw std::invalid_argument("DIPXML cannot retain a degenerate filled board drawing at " + drawing.path());

        out_.begin("Shape");
        out_.attribute("Id", drawing.ordinal());
        out_.attribute("Type", xml_label(kind, drawing_kinds));
        out_.attribute("Layer", xml_label(layer, drawing_layers));
        out_.attribute("LayId", drawing.integer("LayId"));
        if (optional_integer(drawing, "NetNumber", -1) != -1) copy(drawing, "NetId", "NetNumber", Form::attribute);
        if (optional_integer(drawing, "GroupId", -1) != -1) copy(drawing, "Group", "GroupId", Form::attribute);
        out_.attribute("AllLayers", optional_boolean(drawing, "AllLayers", false));
        for (const auto flag : {"Selected", "Locked", "PanelExclude"})
            if (optional_boolean(drawing, flag, false)) copy(drawing, flag, {}, Form::attribute);
        if (kind == 6 || kind == 7) {
            out_.attribute("HorzAlign", xml_label(optional_integer(drawing, "TextHorz", -1), horizontal, horizontal[2]));
            out_.attribute("VertAlign", xml_label(optional_integer(drawing, "TextVert", -1), vertical, vertical[2]));
            copy(drawing, "Inverted", {}, Form::attribute);
        }
        if (kind == 6 || kind == 10)
            out_.attribute("TextAlign", xml_label(optional_integer(drawing, "TextAlign", -1), horizontal, horizontal[2]));
        if (!pcb_board_geometric_drawing(kind) || optional_number(drawing, "TextAngle", 0.) != 0.)
            copy(drawing, "Angle", "TextAngle", Form::attribute);
        if (kind == 6) {
            copy(drawing, "FontVector", "VectorFont", Form::attribute);
            font_size(drawing, "FontSize", Form::attribute);
            const auto stroke = optional_number(drawing, "FontWidth", -2.);
            out_.attribute("FontWidth", current() && stroke >= 0 ? units_.from_shared(stroke) : stroke);
            fields(drawing, {"FontScale", "LineSpacing"}, Form::attribute);
            const auto mono = optional_boolean(drawing, "FontMono", false);
            if (current()) {
                if (optional_boolean(drawing, "VectorFont", true) || mono) out_.attribute("FontMono", mono);
            } else if (mono)
                notices_.add("monospaced-font", "Destination omits monospaced font selection.", drawing, "Drawing text remains available.");
        }
        if (optional_number(drawing, "PenWidth", -1.) != -1.) {
            if (pcb_board_filled_drawing(kind))
                notices_.add("pcb-filled-drawing-stroke", "Cleared a filled board drawing's unused stroke width.",
                    drawing, "Drawing geometry remains.", Severity::info);
            else length(drawing, "LineWidth", "PenWidth", Form::attribute);
        }
        if (kind == 7) {
            fields(drawing, {"PictureRaster", "PictureTransparent"}, Form::attribute);
            out_.attribute("PictureProportions", optional_boolean(drawing, "PictureProportions", false));
            length(drawing, "PictureWidth", {}, Form::attribute);
            length(drawing, "PictureHeight", {}, Form::attribute);
            if (current()) copy(drawing, "PictureFlipped", {}, Form::attribute);
            else if (optional_boolean(drawing, "PictureFlipped", false))
                notices_.add("picture-flipped", "Destination omits the drawing picture-flip setting.", drawing, "The picture source remains available.");
        }
        const auto lines = pcb_children(drawing, "TextLine", "pt");
        const bool text = kind == 6 || kind == 10;
        const bool padding = pcb_board_geometric_drawing(kind) && lines.size() == 1 && lines.front().text("Text").empty();
        if (text) copy(drawing, "FontName");
        if (padding) {
            notices_.add("pcb-geometric-empty-line", "DIPXML omits an empty drawing compatibility line.", drawing,
                "The geometric drawing remains available.", Severity::info);
        } else if (text || !lines.empty()) {
            out_.begin("TextLines");
            for (const auto& line : lines) copy(line, "TextLine", "Text");
            out_.end();
        }
        graphic_points(points, drawing_vertex_element(name_), pcb_board_box(kind));
        if (kind == 7) picture(drawing);
        out_.end();

        for (const auto field : {"Color", "BrushColor", "FontColor", "ShieldGroup"}) {
            if (optional_integer(drawing, field, -1) == -1) continue;
            notices_.add("board-drawing-options", "Destination omits drawing colors or its shield-group assignment.", drawing,
                "The drawing's geometry and layer remain available.");
            break;
        }
    }
    out_.end();
}

void PcbXmlEncoder::picture(const Record& drawing) {
    const auto path = pcb_picture_path(drawing, legacy_picture_files_, notices_);
    const auto variable = std::get<std::u16string>(drawing.get("Picture_File_Variable", u""));
    if (!path.empty() || !variable.empty()) {
        out_.begin("PictureFile");
        scalar("Path", path);
        scalar("Var", variable);
        out_.end();
    }
    if (!drawing.child_count("PictureVector")) return;
    const auto vector = drawing.child("PictureVector");
    out_.begin("PictureVector");
    length(vector, "Width", {}, Form::attribute);
    length(vector, "Height", {}, Form::attribute);
    out_.begin("Polygons");
    for (const auto& polygon : pcb_children(vector, "Polygons", "Polygon")) {
        out_.begin("Polygon");
        graphic_points(pcb_children(polygon, "Points", "Item"));
        out_.end();
    }
    out_.end();
    out_.end();
}

std::vector<Record> PcbXmlEncoder::pours() {
    using namespace pcb_xml_labels;
    const auto pours = pcb_children(board_, "CopperPours", "CopperPour");
    if (pours.empty() && !writes_empty_board_sections()) return {};
    std::vector<Record> filled;
    out_.begin("CopperPours");
    for (const auto& pour : pours) {
        if (!optional_boolean(pour, "Enabled", false))
            throw std::invalid_argument("DIPXML requires an active copper pour at " + pour.path());
        if (!pour.target("Layer")) throw ReferenceError("DIPXML requires the copper pour's layer at " + pour.path());
        const auto area = optional_number(pour, "MinimumArea", 0.);
        if (area < 0.) throw std::invalid_argument("DIPXML minimum copper area must be nonnegative at " + pour.path());
        out_.begin("CopperPour");
        out_.attribute("Id", pour.ordinal());
        copy(pour, "Lay", {}, Form::attribute);
        copy(pour, "NetId", "NetNumber", Form::attribute);
        if (pour.integer("GroupId") >= 0) copy(pour, "Group", "GroupId", Form::attribute);
        enumeration(pour, "Type", pour_kinds, Form::attribute);
        enumeration(pour, "Spoke", spokes, Form::attribute);
        enumeration(pour, "SMD_Spoke", spokes, Form::attribute);
        enumeration(pour, "RatlineMode", pcb_xml_labels::ratlines, Form::attribute);
        fields(pour, {"Selected", "Poured", "UseNetClearance", "Locked", "SnapToBoard", "IslandRegion", "IslandInternal",
            "IslandConnection", "SMD_Separate", "PanelExclude", "Priority"}, Form::attribute);
        if (current() && pour.child_count("Fill")) {
            filled.push_back(pour);
            if (pour.child("Fill").child_count("Regions")) out_.attribute("RegionsDone", true);
        }
        out_.attribute("ViaDirect", optional_boolean(pour, "ViaDirect", false));
        for (const auto name : {"LineWidth", "Clearance", "LineSpacing", "SpokeWidth", "BoardClearance", "SMD_SpokeWidth"})
            out_.attribute(name, units_.from_shared(optional_number(pour, name, 0.)));
        out_.attribute("MinimumArea", units_.area_from_shared(area));
        if (optional_integer(pour, "ShieldGroup", -1) >= 0) {
            if (!initial_profile()) copy(pour, "ShieldGroup", {}, Form::attribute);
            else notices_.add("shield-groups", "Destination omits the copper-pour shield-group assignment.", pour,
                "The current boundary and other pour settings remain.");
        }
        if (optional_integer(pour, "TraceShieldGroup", -1) >= 0) {
            if (profile_.compare({5, 2, 0, 0}) >= 0) copy(pour, "TraceShieldGroup", {}, Form::attribute);
            else notices_.add("pour-trace-shield", "Destination omits the copper-pour trace-shield group.", pour,
                "The current boundary and other pour settings remain.");
        }
        graphic_points(pcb_children(pour, "Points", "pt"));
        out_.end();
        if (!current() && pour.child_count("Fill"))
            notices_.add("pour-fill-recalculation", "Destination omits calculated copper-pour fill.", pour.child("Fill"),
                "The boundary and poured setting are retained. A receiving editor can recalculate the fill.", Severity::info);
    }
    out_.end();
    return filled;
}

} // namespace diptrace::detail
