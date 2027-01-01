#include "pcb_asc_graphics.hpp"
#include "pcb_graphic_geometry.hpp"
#include "pcb_import.hpp"
#include "pcb_import_pour_regions.hpp"

#include <diptrace/geometry.hpp>

#include <array>

namespace diptrace::detail::pcb_asc {
namespace {

constexpr auto drawing_type = "PcbBoardDrawing";
constexpr auto pour_type = "PcbCopperPour";

template<class Add>
void read_points(Reader& input, Add add) {
    while (input.next_kind() == Kind::open) {
        input.begin(u"pt");
        const auto x = length(input), y = length(input);
        input.end();
        add(geometry::Point{x, y});
    }
    input.end();
}

void read_vector(LibraryImport& rows, Node drawing, Fields& fields, std::size_t where) {
    const auto width = take(fields, u"Vector_Width"), height = take(fields, u"Vector_Height");
    auto polygons = take(fields, u"Vector_Polygons");
    if (!width && !height && !polygons) return;
    if (!width || !height || !polygons) throw asc::Error(where, "incomplete PCB ASC vector picture");
    const auto w = read_field(*width, length), h = read_field(*height, length);
    if (w == 0. && h == 0. && polygons->next_kind() == Kind::close) {
        polygons->end();
        return;
    }
    const auto vector = rows.append("PcbVectorPicture", drawing, "PictureVector", {{"Width", w}, {"Height", h}});
    const auto list = rows.append("PcbVectorPolygons", vector, "Polygons");
    while (polygons->next_kind() == Kind::open) {
        polygons->begin(u"Vector_Polygon");
        polygons->begin(u"Points");
        const auto polygon = rows.append("PcbVectorPolygon", list, "Polygon");
        const auto points = rows.append("PcbVectorPoints", polygon, "Points");
        read_points(*polygons, [&](const auto& point) {
            (void)rows.append("PcbVectorPoint", points, "Item", {{"X", point.x}, {"Y", point.y}});
        });
        polygons->end();
    }
    polygons->end();
}

bool read_text_lines(LibraryImport& rows, Node drawing, std::int64_t kind, std::optional<Reader> input,
        std::optional<std::u16string_view> compatibility_line) {
    const auto lines = rows.append("TextLines", drawing, "TextLine");
    const auto add = [&](std::u16string_view line) {
        (void)rows.append("TextLine", lines, "pt", {{"Text", std::u16string(line)}});
    };
    const bool geometric = pcb_board_geometric_drawing(kind);
    if (input) {
        bool first = true;
        while (input->next_kind() == Kind::open) {
            input->begin(u"TextLine");
            const auto line = input->text();
            input->end();
            if (geometric && first && line.empty() && input->next_kind() == Kind::close) {
                input->end();
                return true;
            }
            add(line);
            first = false;
        }
        input->end();
    } else if (compatibility_line) {
        if (geometric && compatibility_line->empty()) return true;
        add(*compatibility_line);
    }
    return false;
}

void bind_layer(LibraryImport& rows, Node drawing, std::int64_t family, std::int64_t selected,
        const GraphicReferences& refs, std::size_t where) {
    if (selected < 0 || (family != copper_drawing_layer && family != custom_drawing_layer)) return;
    const auto choices = family == copper_drawing_layer ? refs.layers : refs.non_signals;
    if (static_cast<std::uint64_t>(selected) >= choices.size()) throw asc::Error(where, "unavailable PCB ASC drawing layer");
    rows.resolve(drawing, "LayerTarget", choices[static_cast<std::size_t>(selected)]);
}

bool bind_graphic_links(LibraryImport& rows, Node owner, std::int64_t group, std::int64_t net,
        const GraphicReferences& refs, std::size_t where) {
    if (group >= 0) {
        const auto target = refs.groups.find(group);
        if (target == refs.groups.end()) throw asc::Error(where, "unavailable PCB ASC graphics group");
        rows.resolve(owner, "Group", target->second);
    }
    if (net < 0) return true;
    const auto target = refs.nets.find(net);
    if (target == refs.nets.end()) return false;
    rows.resolve(owner, "Net", target->second);
    return true;
}

void read_named(LibraryImport& rows, std::string_view type, const Fields& fields, Values& values) {
    for (const auto& [property, field] : fields) {
        const auto name = unicode::to_utf8(property);
        const FieldDefinition* definition;
        try { definition = &rows.definition(type, name); }
        catch (const std::out_of_range&) { throw asc::Error(field.position(), "unmapped PCB ASC graphic field: " + name); }
        add_field(values, *definition, field);
    }
}

void note_import(const Diagnostics& diagnostics, std::size_t count, std::string_view rule, std::string_view message, Severity severity) {
    if (count && diagnostics.report)
        diagnostics.report->notices.push_back({std::string(rule), "asc", std::string(message) + " (" + std::to_string(count) + ").", {}, {},
            severity, Operation::import_, diagnostics.file, diagnostics.label});
}

void read_boundary(LibraryImport& rows, Node owner, Reader& input) {
    const auto vertices = rows.append("Points", owner, "Points");
    read_points(input, [&](const auto& point) { (void)rows.append("Point", vertices, "pt", {{"X", point.x}, {"Y", point.y}}); });
}

bool read_fill_lines(LibraryImport& rows, Node fill, Reader input, bool spokes, bool classified, PcbPourRegionSelections& selections) {
    const auto collection = rows.append(spokes ? "PcbSpokeLines" : "PcbFillLines", fill, spokes ? "SpokeLine" : "Lines");
    const bool supplied = input.next_kind() == Kind::open;
    while (input.next_kind() == Kind::open) {
        input.begin(u"pt");
        const auto x1 = length(input), y1 = length(input), x2 = length(input), y2 = length(input);
        const auto width = spokes ? length(input) : 0.;
        const auto label = input.strict_integer();
        input.end();
        const std::array<NamedValue, 5> fields{{{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}, {"Width", width}}};
        const auto line = rows.append(spokes ? "PcbSpokeLine" : "PcbFillLine", collection, "Line",
            std::span{fields}.first(spokes ? 5 : 4));
        if (classified && label >= 0) selections.emplace_back(line, label);
    }
    input.end();
    return supplied;
}

bool read_fill_polygons(LibraryImport& rows, Node fill, Reader input, bool classified, PcbPourRegionSelections& selections) {
    const auto collection = rows.append("PcbFillPolygons", fill, "Polygons");
    const bool supplied = input.next_kind() == Kind::open;
    while (input.next_kind() == Kind::open) {
        input.begin(u"Poly");
        const auto label = input.strict_integer();
        const auto polygon = rows.append("PcbFillPolygon", collection, "Poly");
        read_boundary(rows, polygon, input);
        if (classified && label >= 0) selections.emplace_back(polygon, label);
    }
    input.end();
    return supplied;
}

} // namespace

GraphicKeys read_board_drawings(LibraryImport& rows, Node board, std::optional<Reader> input,
        const GraphicReferences& refs, const Diagnostics& diagnostics) {
    GraphicKeys keys;
    if (!input) return keys;
    const auto list = rows.append("PcbBoardDrawings", board, "Shapes");
    std::size_t degenerate = 0, cleared_nets = 0, rasters = 0, unresolved_pictures = 0, empty_lines = 0;
    std::size_t inactive_strokes = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Shape");
        const auto where = input->position();
        auto fields = index_fields(*input);
        input->end();
        const auto number = read_field(require(fields, u"OldNumber", where), &Reader::strict_integer);
        const auto layer = key(fields, u"Layer");
        const auto family = key(fields, u"Type", 0), kind = key(fields, u"ShapeType", 0);
        const auto group = key(fields, u"Group"), net = key(fields, u"NetNumber");
        const auto orientation = key(fields, u"Orientation", 0);
        const auto bitmap = key(fields, u"BitmapIndex"), raster = key(fields, u"RasterIndex");
        const auto enabled_field = take(fields, u"Enabled");
        const auto enabled = enabled_field ? read_field(*enabled_field, &Reader::boolean) : true;
        auto coordinates = require(fields, u"Points", where);
        auto text_lines = take(fields, u"TextLines");
        const auto name = take(fields, u"Name");
        const auto compatibility_line = name ? std::optional{read_field(*name, &Reader::text)} : std::nullopt;
        if (!enabled) continue;

        std::vector<geometry::Point> points;
        read_points(coordinates, [&](auto point) { points.push_back(point); });
        if (degenerate_pcb_drawing(kind, points.size(), [&](std::size_t i) { return points[i]; })) {
            ++degenerate;
            continue;
        }
        Values values{{"Enabled", enabled}, {"Layer", family}, {"Type", kind}};
        if (!fields.contains(u"TextAngle")) values.push_back({"TextAngle", static_cast<double>(orientation)});
        const auto has_path = [&](std::u16string_view property) {
            const auto field = fields.find(property);
            return field != fields.end() && !read_field(field->second, &Reader::text).empty();
        };
        if (kind == 7) {
            const auto index = !has_path(u"Picture_File") && !has_path(u"Picture_File_Variable") ? std::max(bitmap, std::int64_t{-1}) : -1;
            values.push_back({"BitmapIndex", index});
            if (index >= 0) ++unresolved_pictures;
        }
        if (raster >= 0) ++rasters;
        const auto drawing = rows.append(drawing_type, list, "Shape", values);
        if (!keys.emplace(number, drawing).second) throw asc::Error(where, "duplicate PCB ASC drawing key");
        read_vector(rows, drawing, fields, where);
        values.clear();
        for (const auto& field : drawing_picture_fields) if (const auto value = take(fields, field.saved))
            add_field(values, rows.definition(drawing_type, field.model), *value);
        if (pcb_board_filled_drawing(kind)) {
            if (const auto stroke = take(fields, u"PenWidth"); stroke && read_field(*stroke, length) != -1.) ++inactive_strokes;
            values.push_back({"PenWidth", -1.});
        }
        read_named(rows, drawing_type, fields, values);
        rows.update(drawing_type, drawing, values);
        bind_layer(rows, drawing, family, layer, refs, where);
        if (!bind_graphic_links(rows, drawing, group, net, refs, where)) ++cleared_nets;
        const auto vertices = rows.append("Points", drawing, "Points");
        for (const auto& point : points)
            (void)rows.append("Point", vertices, "pt", {{"X", point.x}, {"Y", point.y}});
        if (read_text_lines(rows, drawing, kind, text_lines, compatibility_line)) ++empty_lines;
    }
    input->end();
    note_import(diagnostics, degenerate, "degenerate-board-drawing", "Removed degenerate filled board drawings", Severity::info);
    note_import(diagnostics, cleared_nets, "unavailable-graphic-net", "Cleared unavailable board drawing net assignments", Severity::warning);
    note_import(diagnostics, rasters, "picture-raster-cache", "Discarded derived raster cache indices", Severity::info);
    note_import(diagnostics, unresolved_pictures, "unresolved-picture-reference", "Retained picture references awaiting explicit filenames", Severity::warning);
    note_import(diagnostics, empty_lines, "pcb-geometric-empty-line", "Omitted empty PCB drawing compatibility lines", Severity::info);
    note_import(diagnostics, inactive_strokes, "pcb-filled-drawing-stroke", "Cleared unused stroke widths on filled board drawings", Severity::info);
    return keys;
}

GraphicKeys read_board_pours(LibraryImport& rows, Node board, std::optional<Reader> input,
        const GraphicReferences& refs, const Diagnostics& diagnostics) {
    GraphicKeys keys;
    if (!input) return keys;
    const auto collection = rows.append("PcbCopperPours", board, "CopperPours");
    std::size_t cleared_nets = 0, unclassified = 0;
    PcbPourRegionSelections selections;
    while (input->next_kind() == Kind::open) {
        input->begin(u"CopperPour");
        const auto where = input->position();
        auto fields = index_fields(*input);
        input->end();
        const auto number = read_field(require(fields, u"OldNumber", where), &Reader::strict_integer);
        const auto enabled_field = take(fields, u"Enabled");
        if (enabled_field && !read_field(*enabled_field, &Reader::boolean)) continue;
        const auto layer = key(fields, u"Layer"), group = key(fields, u"Group"), net = key(fields, u"NetNumber");
        const auto threshold = read_field(require(fields, u"MinimumArea", where), length);
        const auto minimum_area = threshold * threshold;
        if (!std::isfinite(minimum_area)) throw asc::Error(where, "PCB ASC minimum pour area is out of range");
        auto boundary = require(fields, u"Points", where);
        auto lines = take(fields, u"Lines"), spokes = take(fields, u"SpokeLine"), polygons = take(fields, u"Polygons");
        const auto counted = take(fields, u"Regions_Counted");
        const auto classified = counted && read_field(*counted, &Reader::boolean);
        Values values{{"Enabled", true}, {"MinimumArea", minimum_area}};
        if (!fields.contains(u"RatlineMode")) values.push_back({"RatlineMode", rows.definition(pour_type, "RatlineMode").default_value.value()});
        read_named(rows, pour_type, fields, values);
        const auto pour = rows.append(pour_type, collection, "CopperPour", values);
        if (!keys.emplace(number, pour).second) throw asc::Error(where, "duplicate PCB ASC pour key");
        if (layer >= 0) {
            if (static_cast<std::uint64_t>(layer) >= refs.layers.size()) throw asc::Error(where, "unavailable PCB ASC pour layer");
            rows.resolve(pour, "Layer", refs.layers[static_cast<std::size_t>(layer)]);
        }
        if (!bind_graphic_links(rows, pour, group, net, refs, where)) ++cleared_nets;
        read_boundary(rows, pour, boundary);
        if (!lines && !spokes && !polygons) continue;

        selections.clear();
        const auto fill = rows.append("PcbPourFill", pour, "Fill");
        bool available_geometry = false;
        if (lines) available_geometry |= read_fill_lines(rows, fill, *lines, false, classified, selections);
        if (spokes) available_geometry |= read_fill_lines(rows, fill, *spokes, true, classified, selections);
        if (polygons) available_geometry |= read_fill_polygons(rows, fill, *polygons, classified, selections);
        if (classified) bind_pcb_pour_regions(rows, fill, selections);
        else if (available_geometry) ++unclassified;
    }
    input->end();
    note_import(diagnostics, cleared_nets, "unavailable-graphic-net", "Cleared unavailable copper pour net assignments", Severity::warning);
    note_import(diagnostics, unclassified, "pour-regions-unavailable", "Copper fill region classification is unavailable", Severity::info);
    return keys;
}

} // namespace diptrace::detail::pcb_asc
