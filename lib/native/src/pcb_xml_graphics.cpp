#include "pcb_xml_input.hpp"
#include "pcb_xml_vocabulary.hpp"
#include "pcb_graphic_geometry.hpp"

#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/unicode.hpp>

namespace diptrace::detail {
namespace {
constexpr auto drawing_type = "PcbBoardDrawing";
constexpr auto vector_type = "PcbVectorPicture";
constexpr auto pour_type = "PcbCopperPour";

std::int64_t alignment(XMLFields& f, std::string_view field, std::span<const std::string_view> choices) {
    const auto item = f.take(field);
    return item ? item->choice(choices, choices.back()) : -1;
}

bool degenerate_drawing(LibraryImport& rows, std::int64_t type, LibraryImport::Node drawing) {
    if (type != 3 && type != 5 && type != 9) return false;
    const auto points = rows.children(*rows.child(drawing, "Points"), "pt");
    return degenerate_pcb_drawing(type, points.size(), [&](std::size_t i) {
        return geometry::Point{rows.number("Point", points[i], "X"), rows.number("Point", points[i], "Y")};
    });
}
} // namespace

void PcbXmlInput::drawing_record(Frame& row) {
    using namespace pcb_xml_labels;
    auto& f = row.fields;
    const auto key = f.required("Id").integer();
    remember(drawing_keys_, row, key, "board drawing");
    const auto layer = f.take("Layer"), kind = f.take("Type");
    const auto family = layer ? layer->choice(drawing_layers) : 0;
    const auto type = kind ? kind->choice(drawing_kinds) : 0;
    DrawingLayer selector;
    if (const auto item = f.take("LayId")) {
        if (family == copper_drawing_layer || family == custom_drawing_layer) {
            try {
                selector = item->choice({});
            } catch (const xml::Error&) {
                selector = unicode::from_utf8(item->raw());
            }
        } else (void)item->choice({});
    }
    const auto group = f.integer("Group", -1), net = f.integer("NetId", -1);
    const auto stroke = f.take("LineWidth");
    const auto enabled = f.boolean("Enabled", true);
    rows_.update(drawing_type, row.node, {{"Enabled", enabled}, {"Layer", family}, {"Type", type},
        {"Selected", f.boolean("Selected", false)}, {"AllLayers", f.boolean("AllLayers", false)},
        {"Locked", f.boolean("Locked", false)}, {"PanelExclude", f.boolean("PanelExclude", false)}, {"Inverted", f.boolean("Inverted", false)},
        {"PictureRaster", f.boolean("PictureRaster", false)}, {"PictureProportions", f.boolean("PictureProportions", true)},
        {"PictureFlipped", f.boolean("PictureFlipped", false)}, {"PictureTransparent", f.number("PictureTransparent", 0.)},
        {"PictureWidth", units_.to_shared(f.number("PictureWidth", 0.))}, {"PictureHeight", units_.to_shared(f.number("PictureHeight", 0.))},
        {"Color", std::int64_t{-1}}, {"BrushColor", std::int64_t{-1}}, {"FontColor", std::int64_t{-1}},
        {"FontName", f.text("FontName", u"Tahoma")}, {"FontSize", font_size(f).value_or(1.)},
        {"VectorFont", f.boolean("FontVector", true)}, {"FontMono", f.boolean("FontMono", false)},
        {"FontWidth", xml_font_stroke(f.number("FontWidth", -2.), units_, current_xml_fields_)}, {"FontScale", f.number("FontScale", 1.)},
        {"PenWidth", stroke ? units_.to_shared(stroke->number()) : -1.}, {"TextAngle", f.number("Angle", 0.)},
        {"LineSpacing", f.number("LineSpacing", 1.2)}, {"TextHorz", alignment(f, "HorzAlign", horizontal)},
        {"TextVert", alignment(f, "VertAlign", vertical)}, {"TextAlign", alignment(f, "TextAlign", horizontal)}, {"ShieldGroup", std::int64_t{-1}}});
    for (const auto field : {"TextWidth", "TextHeight"}) if (const auto extent = f.take(field)) (void)extent->number();
    if (!f.has("PictureFile")) rows_.update(drawing_type, row.node, {{"Picture_File", u""}, {"Picture_File_Variable", u""}});
    if (type == 7) rows_.update(drawing_type, row.node, {{"BitmapIndex", std::int64_t{-1}}});
    if (!f.has("Points")) (void)rows_.append("Points", row.node, "Points");
    if (!f.has("TextLines")) (void)rows_.append("TextLines", row.node, "TextLine");
    drawings_.push_back({row.node, row.position, key, family, group, net, std::move(selector), enabled});
}

void PcbXmlInput::pour_record(Frame& row) {
    using namespace pcb_xml_labels;
    auto& f = row.fields;
    const auto key = f.required("Id").integer();
    remember(pour_keys_, row, key, "copper pour");
    const auto enabled = f.boolean("Enabled", true);
    const auto group = f.integer("Group", -1), net = f.integer("NetId", -1);
    const auto layer = f.take("Lay");
    const auto kind = f.take("Type"), spoke = f.take("Spoke"), smd = f.take("SMD_Spoke"), ratline = f.take("RatlineMode");
    const auto area = f.take("MinimumArea");
    if (area && legacy_xml_43_) throw xml::Error(row.position, "PCB XML pour area is unsupported in this revision");
    rows_.update(pour_type, row.node, {{"Enabled", enabled}, {"Selected", f.boolean("Selected", false)},
        {"Poured", f.boolean("Poured", false)}, {"UseNetClearance", f.boolean("UseNetClearance", false)},
        {"Locked", f.boolean("Locked", false)}, {"SnapToBoard", f.boolean("SnapToBoard", false)},
        {"IslandRegion", f.boolean("IslandRegion", false)}, {"IslandInternal", f.boolean("IslandInternal", false)},
        {"IslandConnection", f.boolean("IslandConnection", false)}, {"ViaDirect", f.boolean("ViaDirect", true)},
        {"SMD_Separate", f.boolean("SMD_Separate", false)}, {"PanelExclude", f.boolean("PanelExclude", false)},
        {"Type", kind ? kind->choice(pour_kinds) : 0}, {"Spoke", spoke ? spoke->choice(spokes) : 0},
        {"SMD_Spoke", smd ? smd->choice(spokes) : 0}, {"RatlineMode", ratline ? ratline->choice(ratlines) : 0},
        {"MinimumArea", area ? units_.area_to_shared(area->number()) : 9.}, {"Priority", f.integer("Priority", 0)},
        {"ShieldGroup", f.integer("ShieldGroup", -1)}, {"TraceShieldGroup", f.integer("TraceShieldGroup", -1)}});
    constexpr std::pair<std::string_view, double> lengths[]{{"Clearance", .99}, {"LineWidth", 1.905}, {"LineSpacing", 1.905},
        {"SpokeWidth", .99}, {"SMD_SpokeWidth", .99}, {"BoardClearance", 1.9812}};
    std::vector<NamedValue> values;
    for (const auto& [name, fallback] : lengths) {
        const auto supplied = f.take(name);
        values.push_back({std::string(name), supplied ? units_.to_shared(supplied->number()) : fallback});
    }
    rows_.update(pour_type, row.node, values);
    const auto regions_done = f.boolean("RegionsDone", false);
    if (!f.has("Points")) (void)rows_.append("Points", row.node, "Points");
    pours_.push_back({row.node, row.position, key, group, net, layer ? std::optional{layer->integer()} : std::nullopt,
        enabled, regions_done});
}

bool PcbXmlInput::graphic_record(Frame& row) {
    switch (row.tag) {
    case Tag::drawing: drawing_record(row); break;
    case Tag::pour: pour_record(row); break;
    case Tag::pour_fills: encoded_pour_fills_.emplace(std::move(row.content), row.position); break;
    case Tag::graphic_point: case Tag::picture_point: {
        const auto [x, y] = point(row.fields, "X", "Y", true);
        rows_.update(row.tag == Tag::graphic_point ? "Point" : "PcbVectorPoint", row.node, {{"X", x}, {"Y", y}});
        break;
    }
    case Tag::drawing_line:
        (void)rows_.append("TextLine", row.node, "pt", {{"Text", unicode::from_utf8(row.content)}});
        break;
    case Tag::picture_file: {
        const auto path = row.fields.text("Path", u"");
        rows_.update(drawing_type, row.node, {{"Picture_File", path}, {"Picture_File_Variable", row.fields.text("Var", path)}});
        break;
    }
    case Tag::picture_vector:
        rows_.update(vector_type, row.node, {{"Width", units_.to_shared(row.fields.number("Width", 0.))},
            {"Height", units_.to_shared(row.fields.number("Height", 0.))}});
        if (!row.fields.has("Polygons")) (void)rows_.append("PcbVectorPolygons", row.node, "Polygons");
        break;
    case Tag::picture_polygon:
        if (!row.fields.has("Points")) (void)rows_.append("PcbVectorPoints", row.node, "Points");
        break;
    case Tag::drawings: case Tag::drawing_lines: case Tag::graphic_points: case Tag::picture_polygons: case Tag::picture_points: case Tag::pours:
        break;
    default: return false;
    }
    return true;
}

std::optional<PcbXmlInput::Node> PcbXmlInput::drawing_layer(const DrawingInput& drawing, std::span<const Node> layers,
        const KeyTable& keys, std::string_view type) {
    if (const auto* saved = std::get_if<std::int64_t>(&drawing.layer)) {
        if (*saved == -1) return {};
        const auto selected = keys.find(*saved);
        if (selected != keys.end()) return selected->second;
    } else if (const auto* name = std::get_if<std::u16string>(&drawing.layer)) {
        std::optional<Node> selected;
        for (const auto layer : layers) if (rows_.get(type, layer, "Name") == Value{*name}) {
            if (selected) throw xml::Error(drawing.position, "ambiguous PCB XML drawing layer name");
            selected = layer;
        }
        if (selected) return selected;
    } else if (!layers.empty()) return layers.front();
    throw xml::Error(drawing.position, "unresolved PCB XML drawing layer");
}

bool PcbXmlInput::bind_graphic_links(Node node, std::int64_t group, std::int64_t net, xml::Position at) {
    if (group >= 0) resolved({node, group, at}, group_keys_, "Group", "board graphics group");
    if (net < 0) return true;
    const auto target = net_keys_.find(net);
    if (target == net_keys_.end() || !rows_.boolean("PcbNet", target->second, "Enabled")) return false;
    rows_.resolve(node, "Net", target->second);
    return true;
}

void PcbXmlInput::finish_graphics(std::span<const Node> layers, std::span<const Node> non_signals) {
    finish_pour_fills();
    std::vector<Node> removed;
    std::erase_if(group_keys_, [&](const auto& item) {
        if (rows_.boolean("PcbGroup", item.second, "Enabled")) return false;
        removed.push_back(item.second);
        return true;
    });
    std::size_t degenerate = 0, cleared_nets = 0, empty_lines = 0, inactive_strokes = 0;
    for (const auto& drawing : drawings_) {
        const auto node = drawing.node;
        std::optional<Node> layer;
        if (drawing.family == copper_drawing_layer) layer = drawing_layer(drawing, layers, layer_keys_, "PcbCopperLayer");
        if (drawing.family == custom_drawing_layer) layer = drawing_layer(drawing, non_signals, non_signal_keys_, "PcbNonSignalLayer");
        const auto kind = rows_.integer(drawing_type, node, "Type");
        const bool invalid_shape = drawing.enabled && degenerate_drawing(rows_, kind, node);
        if (!drawing.enabled || invalid_shape) {
            if (invalid_shape) ++degenerate;
            drawing_keys_.erase(drawing.key);
            removed.push_back(node);
            continue;
        }
        if (layer) rows_.resolve(node, "LayerTarget", *layer);
        if (!bind_graphic_links(node, drawing.group, drawing.net, drawing.position)) ++cleared_nets;
        if (pcb_board_filled_drawing(kind) && rows_.number(drawing_type, node, "PenWidth") != -1.) {
            rows_.update(drawing_type, node, {{"PenWidth", -1.}});
            ++inactive_strokes;
        }
        if (pcb_board_geometric_drawing(kind)) {
            const auto lines = rows_.children(*rows_.child(node, "TextLine"), "pt");
            if (lines.size() == 1 && rows_.get("TextLine", lines.front(), "Text") == Value{u""}) {
                removed.push_back(lines.front());
                ++empty_lines;
            }
        }
        if (const auto vector = rows_.child(node, "PictureVector"); vector && rows_.number(vector_type, *vector, "Width") == 0.
                && rows_.number(vector_type, *vector, "Height") == 0.
                && rows_.children(*rows_.child(*vector, "Polygons"), "Polygon").empty()) removed.push_back(*vector);
    }
    for (const auto& pour : pours_) {
        const auto node = pour.node;
        const auto key = pour.layer.value_or(-1);
        const auto target = layer_keys_.find(key);
        if (key != -1 && target == layer_keys_.end()) throw xml::Error(pour.position, "unresolved PCB XML pour layer");
        if (!pour.enabled) {
            pour_keys_.erase(pour.key);
            removed.push_back(node);
            continue;
        }
        if (target != layer_keys_.end()) rows_.resolve(node, "Layer", target->second);
        else if (!pour.layer) {
            if (layers.empty()) throw xml::Error(pour.position, "PCB XML pour needs a copper layer");
            rows_.resolve(node, "Layer", layers.front());
        }
        if (!bind_graphic_links(node, pour.group, pour.net, pour.position)) ++cleared_nets;
    }
    if (!removed.empty()) rows_.assembler().erase_closed_subtrees(removed);
    if (auto* report = diagnostics_.report) {
        if (empty_lines) report->notices.push_back({"pcb-geometric-empty-line", "dipxml", "Omitted " + std::to_string(empty_lines)
            + " empty PCB drawing compatibility lines.", {}, "Drawing geometry remains.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
        if (inactive_strokes) report->notices.push_back({"pcb-filled-drawing-stroke", "dipxml", "Cleared unused stroke widths on "
            + std::to_string(inactive_strokes) + " filled board drawings.", {}, "Drawing geometry remains.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
        if (degenerate) report->notices.push_back({"degenerate-board-drawing", "dipxml", "Removed " + std::to_string(degenerate)
            + " degenerate filled board drawings.", {}, "Usable drawing geometry remains.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
        if (cleared_nets) report->notices.push_back({"graphic-net-normalization", "dipxml", "Cleared unavailable net assignments on "
            + std::to_string(cleared_nets) + " board graphics.", {}, "Drawing and pour geometry remain.", Severity::info,
            Operation::import_, diagnostics_.file, diagnostics_.label});
    }
}

} // namespace diptrace::detail
