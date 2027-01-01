#include "xml_footprint_input.hpp"
#include "schematic_footprint_projection.hpp"
#include "schematic_schema.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/unicode.hpp>
#include <algorithm>
#include <array>
#include <set>

namespace diptrace::detail {
namespace {
using Node = detail::LibraryImport::Node;
using Endpoint = detail::LibraryEndpoint;
using XMLFields = detail::XMLFields;
#include "generated/physical_xml_vocabulary.inc"
#include "generated/library_xml_dialects.inc"
const detail::XMLVocabulary vocabulary{{pattern_number_attributes, pattern_number_attributes_scoped},
    {pattern_boolean_attributes, pattern_boolean_attributes_scoped}, {pattern_number_text, pattern_number_text_scoped},
    {pattern_boolean_text, pattern_boolean_text_scoped}};
std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels,
                    std::int64_t fallback, std::optional<std::string_view> negative = {}) {
    const auto value = fields.take(name); return value ? value->choice(labels, negative) : fallback;
}
enum class Part { footprint, scalar, pads, pad, shapes, drawing, points, point, lines, line,
    holes, hole, dimensions, dimension, groups, group, origin, recovery, possible_names, possible_name,
    users, user, supplier, defpad, category, classifications, classification, type_name, subtype_name,
    model, filename, rotation, offset, zoom };
struct Frame {
    Part part;
    std::string tag, text;
    XMLFields fields;
    xml::Position position;
    std::optional<Node> node;
    std::u16string type_name, subtype_name;
    std::int64_t type_key = -1, subtype_key = -1;
    std::size_t ordinal = 0;
    Frame(Part p, std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at)
        : part(p), tag(name), fields(attrs, vocabulary, name, at), position(at) {}
};

void append_schematic_drawing_boundary(LibraryImport& rows, Node drawings) {
    (void)rows.append_tree(default_schematic_footprint_drawing(), drawings, "Shape");
}

void append_schematic_hole_boundary(LibraryImport& rows, Node holes) {
    (void)rows.append("Hole", holes, "Hole", {{"Enabled", false}, {"Locked", false},
        {"X", 0.}, {"Y", 0.}, {"Diam", 0.}, {"HoleDiam", 0.}});
}
}

struct XmlFootprintInput::Impl final : private LocalFootprint, public xml::Events {
    LibraryImport& build;
    Node current;
    const LibraryXMLResources& resources;
    LengthScale units;
    Diagnostics diagnostics;
    std::string_view format;
    std::set<std::u16string>& used_styles;
    LibraryImport* physical_catalogue;
    bool physical_width;
    bool schematic;
    bool pcb;
    bool legacy_group_positions;
    bool measured_schematic_body = true;
    std::string_view pad_type, hole_type, drawing_type, dimension_type, group_ref;
    bool complete = false;
    std::u16string pattern_key;
    LibraryImport::Fields values;
    std::vector<Frame> frames;
    std::vector<geometry::Point> drawing_points;
    std::vector<std::u16string> drawing_lines;
    std::optional<geometry::Bounds> arc_bounds;
    std::map<std::int64_t, std::int64_t> pad_ids, shape_ids, hole_ids;
    std::map<std::int64_t, std::optional<Node>> group_ids;
    std::size_t group_count = 0;
    std::int64_t active_group_count = 0;
    struct Link { Node node; std::string_view type; std::int64_t group, pad; };
    struct ImplicitStyle { Node node; std::u16string key; };
    struct Dimension { Node node; Endpoint first, second; };
    std::vector<Link> links;
    std::vector<ImplicitStyle> implicit_styles;
    std::vector<Dimension> endpoints;
    std::vector<XMLClassification> classifications;
    std::u16string default_style, category_name;
    std::int64_t category_key = -1;
    bool have_default = false;


    [[noreturn]] static void error(xml::Position at, std::string message) { throw xml::Error(at, std::move(message)); }
    void notice(std::string rule, std::string message, Severity severity = Severity::info) {
        if (diagnostics.report) diagnostics.report->notices.push_back({std::move(rule), std::string(format), std::move(message), {},
            "current data and available relationships retained", severity, Operation::import_, diagnostics.file, diagnostics.label});
    }
    Node one(Node owner, std::string_view kind) {
        const auto value = build.child(owner, kind); if (!value) throw std::logic_error("current constructor lacks required collection"); return *value;
    }
    Frame& push(Part part, std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at, std::optional<Node> node = {}) {
        frames.emplace_back(part, name, attrs, at); frames.back().node = node; return frames.back();
    }
    void scalar(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) { (void)push(Part::scalar, name, attrs, at); }
    void singleton(Frame& parent, std::string_view name, xml::Position at) { parent.fields.claim(name, at); }
    geometry::Point point(XMLFields& fields, std::string_view x = "X", std::string_view y = "Y", double fallback = 0) {
        return units.from_xml({fields.number(x, fallback), fields.number(y, fallback)});
    }
    const RecordInit& style(XMLFields& fields, xml::Position at, std::u16string* selected = nullptr) {
        auto name = fields.required("Style").text(); const auto found = resources.pad_styles.find(name);
        if (found == resources.pad_styles.end()) error(at, "unavailable pad style");
        used_styles.insert(name); if (selected) *selected = std::move(name); return found->second;
    }
    static void id(std::map<std::int64_t, std::int64_t>& ids, std::int64_t key, std::size_t ordinal, xml::Position at) {
        if (!ids.emplace(key, static_cast<std::int64_t>(ordinal)).second) error(at, "duplicate local object Id");
    }
    std::vector<geometry::Point> polygon(Node owner, std::string_view kind) {
        std::vector<geometry::Point> result;
        if (const auto points = build.child(owner, kind))
            for (const auto row : build.children(*points, "pt"))
                result.push_back({build.number("Point", row, "X"), build.number("Point", row, "Y")});
        return result;
    }
    void include_pad(Node node) {
        auto contour = polygon(node, "PadPoints_New"); geometry::Pad pad;
        pad.shape = build.integer(pad_type, node, "PadShape_New"); pad.position = {build.number(pad_type, node, "X"), build.number(pad_type, node, "Y")};
        pad.width = build.number(pad_type, node, "PadWidth_New"); pad.height = build.number(pad_type, node, "PadHeight_New");
        pad.angle = build.number(pad_type, node, "PadAngle"); pad.corner = build.number(pad_type, node, "PadCorner");
        pad.surface = build.boolean(pad_type, node, "SurfacePad"); pad.copper_offset = {build.number(pad_type, node, "PadShape_X"), build.number(pad_type, node, "PadShape_Y")};
        if (schematic) {
            SchematicPadProjection view{pad.position, pad.width, pad.height, pad.corner, false, std::move(contour)};
            if (!prepare_schematic_pad(view, pad.shape, pad.surface, pad.angle)) {
                measured_schematic_body = false;
                return;
            }
            pad.position = view.anchor;
            pad.width = view.width;
            pad.height = view.height;
            pad.corner = view.corner;
            pad.polygon = view.points;
            include(schematic_pad_selection(pad, pad.shape == 20 ? build.number(pad_type, node, "PadHole") : 0.));
        } else {
            pad.polygon = contour;
            include(geometry::pad_bounds(pad));
        }
    }
    void pad(Frame& frame) {
        auto& f = frame.fields; std::u16string key; const auto& source = style(f, frame.position, &key);
        const auto public_id = f.required("Id").integer(); id(pad_ids, public_id, pads.size(), frame.position);
        const auto p = point(f); const bool explicit_standard = f.has("DefStyle");
        std::vector<NamedValue> data{{"StringNumber", f.text("Number", u"")}, {"Name", f.text("Note", u"")},
            {"X", p.x}, {"Y", p.y}, {"PadAngle", f.number("Angle", 0)}, {"Locked", f.boolean("Locked", false)}, {"Standard", f.boolean("DefStyle", false)}};
        if (schematic || pcb) data.push_back({"Id", public_id});
        if (schematic) data.push_back({"Number_New", static_cast<std::int64_t>(pads.size())});
        const auto node = build.append(pad_type, one(current, "Pads"), "Pad", data);
        constexpr std::string_view sides[]{"Top", "Bottom"};
        const auto side = f.take("Side");
        const auto bottom = side && side->choice(sides) == 1;
        const auto style_side = std::ranges::find(source.values, "Sided", &NamedValue::name);
        const auto style_bottom = style_side != source.values.end() && std::get<bool>(style_side->value);
        const bool reflect = !schematic && !pcb && side && bottom != style_bottom;
        detail::apply_library_pad_style(build, node, true, source, pad_type, !schematic && !pcb, reflect);
        if (side) build.update(pad_type, node, {{"Sided", bottom}});
        if (!explicit_standard) implicit_styles.push_back({node, std::move(key)});
        links.push_back({node, pad_type, f.integer("Group", -1), -1}); pads.push_back(node);
        if (!pcb) include_pad(node);
    }
    void font(XMLFields& f, std::string_view type, Node node, bool integral_legacy) {
        const auto legacy = integral_legacy ? static_cast<double>(f.integer("FontSize", 6)) : f.number("FontSize", 6);
        const auto size = f.number("FontSizeFloat", legacy);
        build.update(type, node, {{"FontSize", size}, {"FontMono", f.boolean("FontMono", false)},
            {"FontWidth", xml_font_stroke(f.number("FontWidth", -1), units, physical_width)},
            {"VectorFont", f.boolean("FontVector", true)}, {"FontName", f.text("FontName", u"")}, {"FontScale", f.number("FontScale", 1)}});
        if (const auto width = f.take("TextWidth")) (void)width->number();
        if (const auto height = f.take("TextHeight")) (void)height->number();
    }
    void drawing(Frame& frame) {
        auto& f = frame.fields;
        const auto key = f.required("Id").integer(); id(shape_ids, key, shapes.size(), frame.position);
        const auto token = f.take("Type");
        const auto type = token ? xml_pattern_drawing_type(*token) : 0;
        const bool locked = f.boolean("Locked", false), all_layers = f.boolean("AllLayers", false);
        const auto layer = choice(f, "Layer", layers, 0);
        const auto group = f.integer("Group", -1);
        auto selected = f.integer("PadId", -1); if (!schematic && !pcb && selected == 0) selected = -1;
        const auto line_width = f.take("LineWidth");
        const auto width = line_width ? units.to_shared(line_width->number()) : -1.;
        if (type != 7 && f.has("Lines")) error(frame.position, "geometric XML drawings cannot contain text lines");
        const auto inactive_library_drawing = !schematic && !pcb && type <= 0;
        if ((pcb && physical_catalogue && type <= 0)
                || (inactive_library_drawing && (type < 0 || !std::ranges::any_of(drawing_points,
                    [](auto point) { return point != geometry::Point{}; })))) {
            shapes.push_back({});
            return;
        }
        const auto row = drawing_type;
        const auto collection = one(current, "Shapes");
        Node node = [&] {
            if (schematic) {
                if (shapes.size() == 1) append_schematic_drawing_boundary(build, collection);
                const auto shape = build.append_tree(default_schematic_footprint_drawing(), collection, "Shape");
                build.update(row, shape, {{"Type", type}, {"Locked", locked}, {"Layer", layer}, {"AllLayers", all_layers}, {"Width", width}});
                return shape;
            }
            if (pcb) {
                auto initial = pattern::new_drawing(7).values;
                initial.insert(initial.end(), {{"Type", type}, {"Locked", locked}, {"Layer", layer}, {"AllLayers", all_layers}, {"Width", width}});
                return build.append(row, collection, "Shape", initial);
            }
            values = {{build.field(row, "Type"), type}, {build.field(row, "Locked"), locked},
                {build.field(row, "Layer"), layer}, {build.field(row, "AllLayers"), all_layers}};
            return build.assembler().append(build.assembler().type(row), values, collection, "Shape");
        }();
        const auto points = schematic ? one(node, "Points_New") : build.append("Points", node, "Points_New");
        for (const auto point : drawing_points)
            (void)build.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
        const auto lines = schematic ? one(node, "TextLine") : build.append("TextLines", node, "TextLine");
        if (type == 7) {
            for (auto& line : drawing_lines) (void)build.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
            font(f, row, node, false);
            build.update(row, node, {{"TextShow", choice(f, "TextShow", text_show, 0)}, {"TextAngle", f.number("Angle", 0)},
                {"TextHorz", choice(f, "HorzAlign", horz, 0, horz[2])}, {"TextVert", choice(f, "VertAlign", vert, 0, vert[2])},
                {"TextAlign", choice(f, "TextAlign", horz, 0, horz[2])}, {"LineSpacing", f.number("LineSpacing", 1.2)}});
        } else {
            build.update(row, node, {{"Width", width}});
            if (schematic) include(schematic_drawing_selection(type, drawing_points));
            else if (!pcb) {
                const auto bounds = geometry::drawing_bounds(type, drawing_points);
                include(bounds);
                if (type == 6 && bounds)
                    arc_bounds = arc_bounds ? arc_bounds->united(*bounds) : bounds;
            }
        }
        links.push_back({node, row, group, selected});
        shapes.push_back(inactive_library_drawing ? std::nullopt : std::optional{node});
    }
    void hole(Frame& frame) {
        auto& f = frame.fields; const auto key = f.required("Id").integer(); id(hole_ids, key, holes.size(), frame.position);
        const auto p = point(f); const auto diameter = units.to_shared(f.number("Diam", 0));
        const auto collection = one(current, "Holes");
        if (schematic && holes.size() == 1) append_schematic_hole_boundary(build, collection);
        const auto node = build.append(hole_type, collection, "Hole", {{"Enabled", true}, {"Locked", f.boolean("Locked", false)},
            {"X", p.x}, {"Y", p.y}, {"Diam", diameter}, {"HoleDiam", units.to_shared(f.number("HoleDiam", 0))}});
        links.push_back({node, hole_type, f.integer("Group", -1), -1}); holes.push_back(node);
        if (!pcb) include(geometry::hole_bounds(p, diameter));
    }
    void group(Frame& frame) {
        auto& f = frame.fields; const bool identified = f.has("Id"); auto key = f.integer("Id", static_cast<std::int64_t>(group_count++));
        if (const auto alternative = f.take("Number")) {
            const auto number = alternative->integer(); if (identified && key != number) error(frame.position, "conflicting group keys"); key = number;
        }
        const auto enabled = f.boolean("Enabled", true);
        const bool default_position = format == "elixml" && !legacy_group_positions;
        const bool position_x = default_position || f.has("X");
        const bool position_y = default_position || f.has("Y");
        const auto xy = point(f);
        std::optional<Node> node;
        if (enabled) {
            const auto collection = one(current, "Pattern_Groups");
            if (schematic) node = build.append("LocalGroup", collection, "pt", {{"Enabled", true}, {"Id", active_group_count++}, {"X", xy.x}, {"Y", xy.y}});
            else if (pcb) node = build.append("PcbLocalGroup", collection, "pt", {{"Enabled", true}, {"X", xy.x}, {"Y", xy.y}});
            else {
                node = build.append("PatternLocalGroup", collection, "pt");
                if (position_x || position_y) group_positions.push_back({*node,
                    position_x ? std::optional{xy.x} : std::nullopt, position_y ? std::optional{xy.y} : std::nullopt});
            }
        }
        else notice("local-group-normalization", "Removed an inactive local group; members remain ungrouped.");
        if (!group_ids.emplace(key, node).second) error(frame.position, "duplicate group Id");
    }
    void dimension(Frame& frame) {
        auto& f = frame.fields; const auto node = *frame.node;
        (void)f.integer("Id", static_cast<std::int64_t>(dimensions.size()));
        constexpr std::string_view types[]{"Horizontal", "Vertical", "Free", "Radius", "Pointer"};
        constexpr std::string_view modes[]{"Pad", "Shape", "Hole", "Terminal", "None"};
        constexpr std::string_view unit_names[]{"Common", "inch", "mil", "mm"};
        build.update(dimension_type, node, {{"Type", choice(f, "Type", types, 0)}, {"Layer", choice(f, "Layer", layers, 0)}, {"Locked", f.boolean("Locked", false)}});
        std::array<Endpoint, 2> selections;
        std::size_t side = 0;
        for (const auto suffix : {"1", "2"}) {
            auto& value = selections[side++]; const auto tail = std::string(suffix);
            value.mode = choice(f, "Connected"+tail, modes, -1, "None"); value.object = f.integer("Object"+tail, -1);
            value.subobject = f.integer("SubObject"+tail, -1); value.point = f.integer("Point"+tail, -1);
        }
        for (const auto suffix : {"1", "2", "D"}) {
            const auto x = "X"+std::string(suffix), y = "Y"+std::string(suffix); const auto p = point(f, x, y);
            build.update(dimension_type, node, {{x, p.x}, {y, p.y}});
        }
        font(f, dimension_type, node, true);
        build.update(dimension_type, node, {{"ArrowSize", units.to_shared(f.number("ArrowSize", 0))}, {"Units", choice(f, "Units", unit_names, 0)},
            {"ShowUnits", f.boolean("ShowUnits", true)}, {"Angle", f.number("Angle", 0)}, {"ExternalRadius", f.integer("ExternalRadius", 0)},
            {"PointerMode", choice(f, "PointerMode", pointer_modes, 0)}, {"PointerText", f.text("PointerText", u"")}});
        links.push_back({node, dimension_type, f.integer("Group", -1), -1});
        endpoints.push_back({node, selections[0], selections[1]}); dimensions.push_back(node);
    }
    void catalogue() {
        const auto adaptation = bind_xml_catalogue(build, current, "Pattern", resources.categories, std::move(category_name),
            category_key, one(current, "Pattern_CategoryTypes"), classifications, resources.catalogue_by_name);
        if (adaptation == XMLCatalogueAdaptation::omitted_unnamed_classifications)
            notice("unnamed-library-category", "XML import omits classification selections without a category name.", Severity::warning);
        else if (adaptation == XMLCatalogueAdaptation::normalized)
            notice("library-catalogue-normalization", "Normalized standalone XML catalogue selections.");
    }
    void endpoint(Node source, Endpoint value, std::string_view side) {
        const bool terminal_owner_key = !schematic && !pcb && value.mode == 3;
        const auto key = terminal_owner_key ? value.object : value.subobject;
        if ((terminal_owner_key || (value.mode >= 0 && value.mode <= 2)) && key >= 0) {
            const auto& ids = value.mode == 1 ? shape_ids : value.mode == 2 ? hole_ids : pad_ids;
            const auto found = ids.find(key);
            if (found == ids.end() || (value.mode == 1 && !shapes.at(static_cast<std::size_t>(found->second)))) {
                std::vector<NamedValue> selectors{{"Connected", value.mode}, {"SubObject", value.subobject}, {"Point", value.point}};
                if (terminal_owner_key) selectors.push_back({"Object", value.object});
                build.update(dimension_type, source, {{"Attachment"+std::string(side), UnresolvedReference{std::move(selectors)}}});
                notice("unresolved-local-reference", "A dimension target is unavailable.", Severity::warning); return;
            }
            if (terminal_owner_key) value.object = found->second;
            else value.subobject = found->second;
        }
        detail::bind_library_endpoint(build, source, value, side, *this, dimension_type, drawing_type);
    }
    void finish_pattern(Frame& frame) {
        auto& f = frame.fields; const auto node = current;
        if (!have_default) error(frame.position, "pattern requires DefPad");
        constexpr std::string_view mounting[]{"Through", "SMD", "Chassis", "Mixed", "None"}, orientations[]{"0", "90", "180", "270"};
        const auto type = f.take("Type");
        build.update("Pattern", node, {{"Name", f.text("Name", u"")},
            {"Type", type ? (pcb ? xml_pcb_pattern_type(*type) : type->choice(pattern_types)) : 0},
            {"Mounting", choice(f, "Mounting", mounting, -1, "None")}, {"PatternOrientation", choice(f, "Orientation", orientations, 0)}, {"LockProperties", f.boolean("LockTypeChange", false)}});
        for (const auto name : {"Width", "Height"}) {
            const auto size = units.to_shared(f.number(name, 0));
            if (schematic || pcb) build.update("Pattern", node, {{name, size}});
        }
        for (const auto suffix : {"1", "2", "3"}) build.update("Pattern", node, {{"Spacing"+std::string(suffix), units.to_shared(f.number("Float"+std::string(suffix), 0))}});
        for (const auto suffix : {"1", "2"}) build.update("Pattern", node, {{"Number"+std::string(suffix), f.integer("Int"+std::string(suffix), 0)}});
        if (const auto prefix = f.take("RefDes")) {
            auto value = prefix->text();
            if (schematic || pcb || !value.empty()) build.update("Pattern", node, {{"RefDes", std::move(value)}});
        }
        if (!schematic && (pcb || !physical_catalogue) && f.has("Value"))
            build.update("Pattern", node, {{"Value", f.required("Value").text()}});
        else if (pcb)
            build.assembler().remove_optional(node, build.field("Pattern", "Value"));
        if (schematic || physical_catalogue) pattern_key = f.required("PatternStyle").text();
        for (const auto name : {"Name_Description", "Name_Unique"}) build.update("Pattern", node, {{name, f.text(name, u"")}});
        build.update("Pattern", node, {{"Pattern_Manufacturer", f.text("Manufacturer", u"")}});
        if (const auto sheet = f.take("Datasheet")) { auto value = sheet->text(); if (!value.empty()) build.update("Pattern", node, {{"Datasheet", std::move(value)}}); }
        if (f.has("Id")) (void)f.required("Id").integer();
        for (const auto& implicit : implicit_styles) build.update(pad_type, implicit.node, {{"Standard", !implicit.key.empty() && implicit.key == default_style}});
        for (const auto& link : links) {
            if (link.group >= 0) {
                const auto found = group_ids.find(link.group);
                if (found == group_ids.end()) {
                    build.update(link.type, link.node, {{std::string(group_ref), UnresolvedReference{{{"Index", link.group}}}}});
                    notice("unresolved-local-reference", "A local group is unavailable.", Severity::warning);
                } else if (found->second) build.resolve(link.node, group_ref, *found->second);
            }
            if (link.pad >= 0) {
                const auto found = pad_ids.find(link.pad);
                if (found == pad_ids.end()) {
                    if (pcb) notice("unavailable-drawing-pad", "Detached a footprint drawing from an unavailable pad; geometry remains.");
                    else {
                        build.update(link.type, link.node, {{"Pad", UnresolvedReference{{{"Index", link.pad}}}}});
                        notice("unresolved-local-reference", "A drawing pad target is unavailable.", Severity::warning);
                    }
                } else build.resolve(link.node, "Pad", *pads.at(static_cast<std::size_t>(found->second)));
            }
        }
        for (const auto& item : endpoints) { endpoint(item.node, item.first, "1"); endpoint(item.node, item.second, "2"); }
        if (physical_catalogue)
            // PCB footprint selections may have a key with no saved label.
            read_xml_classifications(build, current, "Pattern", *physical_catalogue, resources.categories,
                std::move(category_name), category_key, one(current, "Pattern_CategoryTypes"), classifications, !pcb);
        else catalogue();
        if (schematic) {
            if (measured_schematic_body && body)
                build.update("Pattern", node, {{"Width", body->width() > 0. ? body->width() : .0001},
                    {"Height", body->height() > 0. ? body->height() : .0001}});
            (void)build.append_tree(schematic_xml_boundary_pad(), one(current, "Pads"), "Pad");
            // Metadata alone does not define a drawing or hole address space.
            if (pads.size() > 1 || shapes.size() > 1 || holes.size() > 1 || !endpoints.empty()) {
                const auto drawings = one(current, "Shapes"), drills = one(current, "Holes");
                if (shapes.size() == 1) append_schematic_drawing_boundary(build, drawings);
                if (holes.size() == 1) append_schematic_hole_boundary(build, drills);
                append_schematic_drawing_boundary(build, drawings);
                append_schematic_hole_boundary(build, drills);
            }
        }
        else if (!pcb) {
            // Legacy component XML positions already use the centered group frame.
            const auto center = body ? standalone_xml_footprint_center(*body, arc_bounds, units) : geometry::Point{};
            center_library_footprint(build, node, *this, center, !legacy_group_positions);
        }
    }

public:
    Impl(LibraryImport& owner, Node pattern, const LibraryXMLResources& styles, bool use_physical_width,
         Diagnostics report, std::string_view file_format, std::set<std::u16string>& used, LibraryImport* inherited_catalogue,
         XmlFootprintTarget target, bool use_legacy_group_positions)
        : build(owner), current(pattern), resources(styles), units(styles.header.units),
          diagnostics(std::move(report)), format(file_format), used_styles(used), physical_catalogue(inherited_catalogue),
          physical_width(use_physical_width), schematic(target == XmlFootprintTarget::schematic_cache), pcb(target == XmlFootprintTarget::pcb_cache),
          legacy_group_positions(use_legacy_group_positions),
          pad_type(schematic ? "Pad" : "LibraryPad"), hole_type(schematic ? "Hole" : "LibraryHole"),
          drawing_type(schematic ? "PatternDrawing" : "LibraryPatternDrawing"),
          dimension_type(schematic ? "Dimension" : "LibraryDimension"), group_ref(schematic ? "GroupRef" : "Group") {
        pads.push_back({});
        shapes.push_back({});
        holes.push_back({});
        if (schematic) (void)build.append_tree(schematic_xml_boundary_pad(), one(current, "Pads"), "Pad");
    }
    std::optional<Node> pad_by_key(std::int64_t key) const {
        const auto found = pad_ids.find(key);
        return found == pad_ids.end() ? std::nullopt : pads.at(static_cast<std::size_t>(found->second));
    }
    XmlFootprintMemberOrdinals take_member_ordinals() {
        const auto compact = [](auto keys, const auto& slots) {
            if (keys.empty()) return keys;
            // Local attachment assembly reserves index zero and can have empty
            // drawing slots. Placed rows use only the retained owned records.
            std::vector<std::int64_t> indices(slots.size(), -1);
            std::int64_t count = 0;
            for (std::size_t i = 0; i < slots.size(); ++i) if (slots[i]) indices[i] = count++;
            for (auto& entry : keys) entry.second = indices[static_cast<std::size_t>(entry.second)];
            std::erase_if(keys, [](const auto& entry) { return entry.second < 0; });
            return keys;
        };
        return {compact(std::move(shape_ids), shapes), compact(std::move(hole_ids), holes)};
    }
    const std::u16string& key() const { return pattern_key; }
    bool finished() const noexcept { return complete; }

    void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) override {
        if (frames.empty()) {
            if (complete || name != "Pattern") error(at, "expected one Pattern record");
            (void)push(Part::footprint, name, attrs, at, current);
            return;
        }
        auto& parent = frames.back();
        const auto owner = parent.node;
        if (parent.part == Part::footprint) {
            Part part;
            if (name == "Pads") part = Part::pads; else if (name == "Shapes") part = Part::shapes; else if (name == "Holes") part = Part::holes;
            else if (name == "Dimensions") part = Part::dimensions; else if (name == "Groups") part = Part::groups; else if (name == "DefPad") part = Part::defpad;
            else if (name == "Category") part = Part::category; else if (name == "Origin") part = Part::origin; else if (name == "RecoveryCode") part = Part::recovery;
            else if (name == "PossibleNames") part = Part::possible_names; else if (name == "AddFields") part = Part::users;
            else if (name == "Suppliers" && !physical_catalogue) part = Part::supplier; else if (name == "Model3D") part = Part::model;
            else { scalar(name, attrs, at); return; }
            singleton(parent, name, at); (void)push(part, name, attrs, at, part == Part::model ? std::optional<Node>{one(current, "Model3D")} : current);
        } else if (parent.part == Part::pads && name == "Pad") (void)push(Part::pad, name, attrs, at);
        else if (parent.part == Part::shapes && name == "Shape") {
            drawing_points.clear();
            drawing_lines.clear();
            (void)push(Part::drawing, name, attrs, at);
        } else if (parent.part == Part::drawing && (name == "Points" || name == "Lines" || name == "TextLines")) {
            const bool points = name == "Points"; singleton(parent, points ? "Points" : "Lines", at);
            (void)push(points ? Part::points : Part::lines, name, attrs, at);
        } else if (parent.part == Part::points && (name == "Item" || name == "Point")) (void)push(Part::point, name, attrs, at, owner);
        else if (parent.part == Part::lines && (name == "Item" || name == "TextLine")) (void)push(Part::line, name, attrs, at, owner);
        else if (parent.part == Part::holes && name == "Hole") (void)push(Part::hole, name, attrs, at);
        else if (parent.part == Part::dimensions && name == "Dimension") {
            const auto collection = one(current, "Dimensions");
            const auto node = [&] {
                if (!schematic && !pcb) return build.append(dimension_type, collection, "Dimension");
                auto defaults = pattern::new_dimension();
                defaults.type = dimension_type;
                return build.append_tree(defaults, collection, "Dimension");
            }();
            (void)push(Part::dimension, name, attrs, at, node);
        } else if (parent.part == Part::groups && (name == "Group" || name == "Item")) (void)push(Part::group, name, attrs, at);
        else if (parent.part == Part::possible_names && name == "PossibleName") (void)push(Part::possible_name, name, attrs, at);
        else if (parent.part == Part::users && name == "AddField") (void)push(Part::user, name, attrs, at);
        else if (parent.part == Part::category && name == "CategoryTypes") { singleton(parent, name, at); (void)push(Part::classifications, name, attrs, at); }
        else if (parent.part == Part::classifications && name == "CategoryType") (void)push(Part::classification, name, attrs, at);
        else if (parent.part == Part::classification && (name == "Type" || name == "SubType")) {
            singleton(parent, name, at); (void)push(name == "Type" ? Part::type_name : Part::subtype_name, name, attrs, at);
        } else if (parent.part == Part::model && (name == "Filename" || name == "Rotate" || name == "Offset" || name == "Zoom")) {
            singleton(parent, name, at);
            const auto part = name == "Filename" ? Part::filename : name == "Rotate" ? Part::rotation : name == "Offset" ? Part::offset : Part::zoom;
            (void)push(part, name, attrs, at, part == Part::filename ? owner : std::optional<Node>{one(*owner, name)});
        } else if (parent.part == Part::scalar || parent.part == Part::line || parent.part == Part::possible_name) error(at, "unexpected nested scalar content");
        else if (parent.part == Part::pad || parent.part == Part::drawing || parent.part == Part::hole || parent.part == Part::dimension || parent.part == Part::group
                 || parent.part == Part::origin || parent.part == Part::recovery || parent.part == Part::category || parent.part == Part::user || parent.part == Part::supplier
                 || parent.part == Part::model || parent.part == Part::filename || parent.part == Part::rotation || parent.part == Part::offset || parent.part == Part::zoom
                 || parent.part == Part::point || parent.part == Part::type_name || parent.part == Part::subtype_name || parent.part == Part::defpad) scalar(name, attrs, at);
        else error(at, "unexpected XML pattern record: "+std::string(name));
    }
    void end(std::string_view, xml::Position at) override {
        auto& frame = frames.back(); auto& f = frame.fields;
        switch (frame.part) {
        case Part::scalar: {
            f.finish(); auto& parent = frames[frames.size()-2];
            parent.fields.insert(frame.tag, std::move(frame.text), detail::xml_content_role(vocabulary, parent.tag, frame.tag), frame.position); break;
        }
        case Part::footprint: finish_pattern(frame); complete = true; break;
        case Part::pad: pad(frame); break;
        case Part::drawing: drawing(frame); break;
        case Part::hole: hole(frame); break;
        case Part::group: group(frame); break;
        case Part::dimension: dimension(frame); break;
        case Part::defpad: {
            const auto& source = style(f, at, &default_style); detail::apply_library_pad_style(build, current, false, source); have_default = true; break;
        }
        case Part::point: {
            drawing_points.push_back(units.from_xml({f.required("X").number(), f.required("Y").number()})); break;
        }
        case Part::line: drawing_lines.push_back(unicode::from_utf8(frame.text)); break;
        case Part::possible_name: (void)build.append("PossibleName", one(current, "PossibleNames"), "PossibleName", {{"Name", unicode::from_utf8(frame.text)}}); break;
        case Part::origin: {
            constexpr std::string_view common[]{"Show", "Hide"}, court[]{"Show", "Hide", "Show if not center"}; const auto p = point(f);
            auto visibility = choice(f, "Common", common, 1); if (visibility == 2) visibility = 1;
            build.update("Pattern", current, {{"OriginX", p.x}, {"OriginY", p.y}, {"OriginCross", f.boolean("Cross", true)}, {"OriginCircle", f.boolean("Circle", true)},
                {"OriginCommon", visibility}, {"OriginCourtyard", choice(f, "Courtyard", court, 0)}}); break;
        }
        case Part::recovery: build.update("Pattern", current, {{"RecoveryCode", unicode::from_utf8(frame.text)}, {"RecoveryCode_Generator", f.boolean("Generator", true)}, {"RecoveryCode_Model", f.boolean("Model", true)}}); break;
        case Part::category: category_name = f.text("Name", u""); category_key = f.integer("Index", -1); break;
        case Part::classification: {
            if (!f.has("Type")) error(at, "classification requires Type");
            classifications.push_back({std::move(frame.type_name), std::move(frame.subtype_name), frame.type_key, frame.subtype_key}); break;
        }
        case Part::type_name: case Part::subtype_name: {
            auto& owner = frames[frames.size()-2]; const auto key = f.integer("Index", -1);
            if (frame.part == Part::type_name) { owner.type_name = unicode::from_utf8(frame.text); owner.type_key = key; }
            else { owner.subtype_name = unicode::from_utf8(frame.text); owner.subtype_key = key; } break;
        }
        case Part::user: {
            constexpr std::string_view types[]{"Text", "Link"}; (void)build.append("UserField", one(current, "UserFields"), "UserField",
                {{"Name", f.text("Name", u"")}, {"Value", f.text("Text", u"")}, {"Type", choice(f, "Type", types, 0)}}); break;
        }
        case Part::supplier: {
            std::vector<NamedValue> data; bool populated = false;
            for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
                auto value = f.text(name, u""); populated |= !value.empty(); data.push_back({name, std::move(value)});
            }
            if (populated) (void)build.append("Suppliers", current, "Suppliers", data);
            break;
        }
        case Part::model: {
            constexpr std::string_view names[]{"mm", "mil", "inch", "Wings"}, types[]{"File", "IPC-7351", "Outline"}; const auto p = point(f, "IPC_XOff", "IPC_YOff");
            build.update("Model3D", *frame.node, {{"Mirror", f.boolean("Mirror", false)}, {"NoSearch", f.boolean("NoSearch", false)}, {"KeepPins", f.boolean("KeepPins", false)},
                {"Units", choice(f, "Units", names, 0, "Wings")}, {"Type", choice(f, "Type", types, 0)}, {"IPC_XOff", p.x}, {"IPC_YOff", p.y},
                {"AutoHeight", units.to_shared(f.number("AutoHeight", 0))}, {"AutoColor", f.integer("AutoColor", 0x4b4b4b)}}); break;
        }
        case Part::filename: {
            const auto path = f.text("Path", u""); build.update("Model3D", *frame.node, {{"Model3DFile", path}, {"Model3DFile_Variable", f.text("Var", path)}}); break;
        }
        case Part::rotation: case Part::offset: case Part::zoom: {
            const auto type = frame.part == Part::rotation ? "ModelRotate" : frame.part == Part::offset ? "ModelOffset" : "ModelZoom";
            for (const auto axis : {"X", "Y", "Z"}) {
                auto value = f.number(axis, frame.part == Part::zoom ? 1 : 0);
                if (frame.part == Part::offset) value = units.to_shared(value)*(std::string_view(axis) == "Y" ? -1 : 1);
                build.update(type, *frame.node, {{axis, value}});
            } break;
        }
        default: break; // Structural containers have no scalar fields.
        }
        if (frame.part != Part::scalar) f.finish();
        frames.pop_back();
    }
    void text(std::string_view content, xml::Position at) override {
        if (frames.empty()) return;
        const auto part = frames.back().part;
        if (part == Part::scalar || part == Part::line || part == Part::possible_name || part == Part::recovery || part == Part::type_name || part == Part::subtype_name)
            frames.back().text.append(content);
        else if (!std::all_of(content.begin(), content.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; })) error(at, "unexpected XML pattern text");
    }
    void comment(std::string_view, xml::Position at) override { if (!frames.empty()) error(at, "unsupported comment in XML pattern data"); }
    void instruction(std::string_view, std::string_view, xml::Position at) override { if (!frames.empty()) error(at, "unsupported instruction in XML pattern data"); }
};

void append_schematic_footprint_boundary(LibraryImport& rows, LibraryImport::Node pattern) {
    (void)rows.append_tree(schematic_xml_boundary_pad(), rows.child(pattern, "Pads").value(), "Pad");
    append_schematic_drawing_boundary(rows, rows.child(pattern, "Shapes").value());
    append_schematic_hole_boundary(rows, rows.child(pattern, "Holes").value());
}

XmlFootprintInput::XmlFootprintInput(LibraryImport& build, Node pattern, const LibraryXMLResources& resources,
    bool physical_width, Diagnostics diagnostics, std::string_view format, std::set<std::u16string>& used,
    LibraryImport* physical_catalogue, XmlFootprintTarget target, bool legacy_group_positions)
    : impl_(std::make_unique<Impl>(build, pattern, resources, physical_width,
         std::move(diagnostics), format, used, physical_catalogue, target, legacy_group_positions)) {}
XmlFootprintInput::~XmlFootprintInput() = default;
const XMLVocabulary& xml_physical_vocabulary() { return vocabulary; }
std::int64_t xml_pattern_drawing_type(const XMLValue& value) { return value.choice(drawing_types); }
std::int64_t xml_pcb_pattern_type(const XMLValue& value) {
    static constexpr auto labels = [] {
        std::array<std::string_view, 21> result{};
        std::ranges::copy(pattern_types, result.begin());
        result[11] = "11"; result[12] = "12"; result[13] = "13"; result[17] = "17"; result[18] = "18"; result[19] = "19";
        result[14] = "Pad"; result[15] = "MtHole"; result[16] = "Via"; result[20] = "Fiducial";
        return result;
    }();
    return value.choice(labels);
}
void XmlFootprintInput::start(std::string_view name, std::span<const xml::Attribute> attributes, xml::Position at) {
    impl_->start(name, attributes, at);
}
void XmlFootprintInput::end(std::string_view name, xml::Position at) { impl_->end(name, at); }
void XmlFootprintInput::text(std::string_view value, xml::Position at) { impl_->text(value, at); }
void XmlFootprintInput::comment(std::string_view value, xml::Position at) { impl_->comment(value, at); }
void XmlFootprintInput::instruction(std::string_view target, std::string_view value, xml::Position at) {
    impl_->instruction(target, value, at);
}
std::optional<XmlFootprintInput::Node> XmlFootprintInput::pad_by_key(std::int64_t key) const { return impl_->pad_by_key(key); }
XmlFootprintMemberOrdinals XmlFootprintInput::take_member_ordinals() { return impl_->take_member_ordinals(); }
const std::u16string& XmlFootprintInput::key() const { return impl_->key(); }
bool XmlFootprintInput::complete() const { return impl_->finished(); }
} // namespace diptrace::detail
