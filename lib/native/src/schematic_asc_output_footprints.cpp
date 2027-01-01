#include "schematic_asc_encoder.hpp"
#include "schematic_footprint_projection.hpp"

#include <diptrace/detail/asc_pad.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {

bool same_point(geometry::Point a, geometry::Point b) {
    return round_four_decimals(a.x) == round_four_decimals(b.x) && round_four_decimals(a.y) == round_four_decimals(b.y);
}

std::int64_t compatibility_layer(std::int64_t layer) {
    if (layer == 17 || layer == 19 || layer == 21) return 6;
    return layer > 14 ? 1 : layer;
}

std::int64_t group_index(const Record& member, std::size_t group_count) {
    return output_ordinal(member, "GroupRef", "Group", group_count, "ASC footprint");
}

struct DimensionFields {
    std::string_view mode, object, member, point, attachment, container;
};
constexpr DimensionFields dimension_fields[]{
    {"Connected1", "Object1", "SubObject1", "Point1", "Attachment1", "AttachmentContainer1"},
    {"Connected2", "Object2", "SubObject2", "Point2", "Attachment2", "AttachmentContainer2"},
};

void rebase_dimension_member(const SchematicOutputRecords& records, const Record& dimension, const Record& pattern,
                             const SchematicFootprintProjection& view, const DimensionFields& names,
                             std::int64_t mode, std::int64_t& position) {
    const auto kind = mode == 1 ? "Shapes" : mode == 2 ? "Holes" : "Pads";
    if (mode < 0 || mode > 3 || !records.changed(pattern, kind)) return;
    const auto selection = dimension.get(names.attachment);
    const auto* linked = std::get_if<Record>(&selection);
    auto target = linked ? std::optional{*linked} : dimension.target(names.container);
    if (target) {
        while (target && target->kind() != "Pad" && target->kind() != "Shape" && target->kind() != "Hole")
            target = target->parent();
        if (!target) throw ReferenceError("ASC cannot locate the dimension's physical object at " + dimension.path());
        position = static_cast<std::int64_t>(records.ordinal(*target));
        return;
    }
    const auto& rows = mode == 1 ? view.drawings : mode == 2 ? view.holes : view.pads;
    if (rows.size() > 2 && position > 0 && static_cast<std::uint64_t>(position) < rows.size() - 1
            && rows[static_cast<std::size_t>(position)].ordinal() != static_cast<std::size_t>(position))
        throw ReferenceError("ASC compaction would reinterpret an unavailable dimension target at " + dimension.path());
}

} // namespace

void SchematicAscEncoder::physical_points(std::string_view name, std::span<const geometry::Point> points,
                                          double x_scale, double y_scale) {
    begin(name);
    for (const auto vertex : points) point(vertex.x / x_scale, vertex.y / y_scale);
    out.end();
}

void SchematicAscEncoder::footprint_pad(const SchematicFootprintProjection& footprint, std::size_t index,
                                        std::size_t groups, const Record* cache_defaults) {
    const auto& pad = footprint.pads[index];
    const auto view = footprint.pad(index);
    const auto shape = pad.integer("PadShape_New");
    const auto angle = pad.number("PadAngle");
    constexpr auto pi = std::numbers::pi;
    const bool inverted = std::abs(angle) >= .001 && std::abs(angle - pi) >= .001;
    PadContour old{shape, view.width, view.height, view.points};
    if (std::fmod(round_integral(angle * 180. / pi), 90.) != 0. || shape >= 3 || (shape == 2 && view.corner != 0.))
        old = asc_pad_contour(shape, view.width, view.height, view.corner, view.points, angle - (inverted ? pi / 2. : 0.));
    const bool active = pad.follows_ordinal("Number_New");
    auto number = active ? static_cast<std::int64_t>(index) : pad.integer("Number_New");
    const bool interior = index > 0 && index + 1 < footprint.pads.size();
    if (interior && !active && number == static_cast<std::int64_t>(index)) {
        number = -1;
        notices.add("pad-activity-marker", "An inactive pad marker would match its new ordinal.", pad,
                    "The pad remains inactive in the output.", Severity::info);
    }
    begin("Pad");
    count(index);
    text_value(pad.text("StringNumber"), pad);
    text_value(pad.text("Name"), pad);
    const auto center = interior ? footprint.frame.center : geometry::Point{0, 0};
    real(view.anchor.x - center.x);
    real(view.anchor.y - center.y);
    if (cache_defaults) value("Number", number, pad);
    value("Number", shape == 20 ? -1 : number, pad);
    value("Number_New", number, pad);
    value("Inverted", inverted, pad);
    fields(pad, {"Locked", "Sided"});
    const auto top_mask = mask_state(pad, "DisableTopMask"), bottom_mask = mask_state(pad, "DisableBottomMask");
    const auto top_paste = mask_state(pad, "DisableTopPaste"), bottom_paste = mask_state(pad, "DisableBottomPaste");
    value("CustomSwell", top_mask == 3 || bottom_mask == 3 ? -1000. : pad.number("CustomSwell_New"), pad);
    value("CustomShrink", top_paste == 3 || bottom_paste == 3 ? -1000. : pad.number("CustomShrink_New"), pad);
    fields(pad, {"CustomSwell_New", "CustomShrink_New"});
    value("PadWidth", old.width, pad);
    value("PadHeight", old.height, pad);
    fields(pad, {"PadHole", "PadHoleH", "PadHoleType", "SurfacePad"});
    value("PadShape", old.shape, pad);
    fields(pad, {"PadShape_New", "PadAngle", "PadShape_X", "PadShape_Y"});
    value("PadCorner", view.corner, pad);
    value("PadWidth_New", view.width, pad);
    value("PadHeight_New", view.height, pad);
    value("Group", group_index(pad, groups), pad);
    const bool standard = view.standard && std::abs(angle) < .001;
    value("Standard", standard, pad);
    if (view.standard && !standard)
        notices.add("pad-standard-orientation", "A rotated default pad uses explicit geometry in ASC.", pad,
                    "The current model retains its default-style choice.", Severity::info);
    physical_points(cache_defaults ? "Point" : "Points", old.points);
    // Emit authoritative vertices whenever reusing the old outline would
    // change them at ASC's storage precision, on either coordinate axis.
    if (!std::ranges::equal(old.points, view.points, same_point)) physical_points("PadPoints_New", view.points);
    pad_terminals(pad);
    if (cache_defaults)
        fields(*cache_defaults, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "CustomSwell_New", "CustomShrink_New"});
    fields(pad, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
    mask_segments(pad);
    out.end();
}

void SchematicAscEncoder::footprint_drawing(const SchematicFootprintProjection& footprint, std::size_t index,
                                            std::size_t groups, bool cached) {
    const auto& shape = footprint.drawings[index];
    const bool interior = index > 0 && index + 1 < footprint.drawings.size();
    const auto kind = footprint.refresh && !interior ? 0 : shape.integer("Type");
    auto points = schematic_points(shape, "Points_New");
    if (interior && kind > 0) for (auto& vertex : points) {
        vertex.x -= footprint.frame.center.x;
        vertex.y -= footprint.frame.center.y;
        // Derive the legacy outline from the same coordinates that survive
        // a reopen of the authoritative absolute table.
        if (kind != 7) {
            vertex.x = round_four_decimals(vertex.x);
            vertex.y = round_four_decimals(vertex.y);
        }
    }
    const auto layer = shape.integer("Layer");
    const auto angle = shape.number("TextAngle");
    const auto width = shape.number("Width");
    const auto pen = width < 0. ? (options_.line_width ? options_.line_width(layer) : .1) : width;
    if (!std::isfinite(pen) || pen < 0.) throw std::invalid_argument(shape.path() + ": invalid ASC pen width");
    std::vector<std::u16string> lines;
    for (const auto& line : schematic_children(shape, "TextLine", "pt")) lines.push_back(line.text("Text"));
    std::array<geometry::Point, 3> corners{};
    if (kind == 7) {
        if (points.empty()) throw std::invalid_argument(shape.path() + ": ASC text requires an anchor");
        std::vector<std::u16string_view> text_lines(lines.begin(), lines.end());
        const auto family = shape.text("FontName");
        const auto style = library_text_style(shape, family, true, false);
        const auto sign = [](std::int64_t alignment) { return (alignment > 0) - (alignment < 0); };
        const text::Drawing drawing{points.front(), text_lines, style, angle, shape.number("LineSpacing"),
            sign(shape.integer("TextHorz")), sign(shape.integer("TextVert"))};
        const auto box = style.vector ? text_layout().legacy_pattern_bounds(drawing) : text_layout().bounds(drawing, text::DrawingKind::footprint);
        corners[0] = {box.left, box.top};
        corners[1] = {box.right, box.bottom};
    } else if (points.size() > 1) std::copy_n(points.begin(), std::min(corners.size(), points.size()), corners.begin());
    const auto x_scale = footprint.frame.width, y_scale = footprint.frame.height;
    if ((x_scale == 0 || y_scale == 0) && !points.empty())
        throw std::invalid_argument(shape.path() + ": normalized ASC drawing needs nonzero footprint dimensions");
    begin("Shape");
    out.integer(cached ? kind : std::max(std::int64_t{0}, kind));
    out.boolean(shape.boolean("Locked"));
    out.integer(compatibility_layer(layer));
    for (const auto corner : corners) {
        real(x_scale ? corner.x / x_scale : 0.);
        real(y_scale ? corner.y / y_scale : 0.);
    }
    text_value(lines.empty() ? std::u16string{} : lines.front(), shape);
    text_value(shape.text("FontName"), shape);
    out.boolean(shape.boolean("VectorFont"));
    for (const auto name : {"FontSize", "FontScale", "FontWidth"}) real(shape.number(name));
    out.number(round_integral(angle / (std::numbers::pi / 2.)));
    real(pen);
    out.integer(shape.integer("TextShow"));
    out.end();
    if (!points.empty()) physical_points(cached ? "Point" : "Points", points, x_scale, y_scale);
    fields(shape, {"Width", "Layer", "TextHorz", "TextVert", "TextAlign", "LineSpacing", "TextAngle"});
    if (!points.empty()) physical_points("Points_New", points);
    // Write a counted list whenever the compatibility header would recover different text.
    if (lines.size() > 1 || (lines.empty() ? kind == 7 : kind != 7 && lines.front().empty())) {
        begin("TextLine");
        count(lines.size());
        for (const auto& line : lines) value("pt", line, shape);
        out.end();
    }
    field(shape, "AllLayers");
    value("Group", group_index(shape, groups), shape);
    if (!std::holds_alternative<Null>(shape.get("Pad")))
        notices.add("shape-pad-id", "ASC omits footprint drawing-to-pad associations.", shape,
                    "The source association stays in the model.");
    report_font_projection(notices, shape, true, false);
}

void SchematicAscEncoder::footprint_dimensions(const Record& pattern, const SchematicFootprintProjection& view,
                                               std::size_t groups) {
    begin("Dimensions");
    const auto center = view.frame.center;
    for (const auto& dimension : records_.children(pattern, "Dimensions", "Dimension")) {
        begin("Dimension");
        fields(dimension, {"Enabled", "Locked", "Type"});
        for (const auto& names : dimension_fields) {
            const auto mode = dimension.integer(names.mode);
            auto object = dimension.integer(names.object), member = dimension.integer(names.member);
            rebase_dimension_member(records_, dimension, pattern, view, names, mode, mode == 3 ? object : member);
            value(names.mode, mode, dimension);
            value(names.object, object, dimension);
            value(names.member, member, dimension);
            field(dimension, names.point);
        }
        field(dimension, "Layer");
        for (const auto name : {"X1", "Y1", "X2", "Y2", "XD", "YD"})
            value(name, dimension.number(name) - (name[0] == 'X' ? center.x : center.y), dimension);
        fields(dimension, {"ArrowSize", "Units", "VectorFont", "FontName", "FontSize", "FontScale", "FontWidth",
            "ShowUnits", "Angle", "ExternalRadius", "PointerMode", "PointerText"});
        value("Group", group_index(dimension, groups), dimension);
        report_font_projection(notices, dimension, true, false);
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::footprint_model(const Record& pattern, bool cached, bool refresh) {
    const auto model = pattern.child("Model3D");
    begin("Model3D");
    optional_text(model, "Model3DFile");
    const auto filename = std::get<std::u16string>(model.get("Model3DFile", u""));
    const auto variable = variable_path(std::get<std::u16string>(model.get("Model3DFile_Variable", u"")), filename, !cached && refresh);
    value("Model3DFile_Variable", !cached && variable.find_first_not_of(u" \t\r\n") == std::u16string::npos
        ? filename : variable, model);
    begin("pt");
    for (const auto name : {"Rotate", "Offset", "Zoom"}) {
        const auto vector = model.child(name);
        for (const auto axis : {"X", "Y", "Z"}) real(vector.number(axis));
    }
    for (const auto name : {"Mirror", "NoSearch", "Units", "IPC_XOff", "IPC_YOff", "AutoHeight", "AutoColor", "Type", "KeepPins"})
        scalar(model.get(name), model);
    out.end();
    out.end();
}

void SchematicAscEncoder::placed_footprint(const Record& part) {
    footprint(records_.footprint(part), part.boolean("Enabled"), false);
}

void SchematicAscEncoder::footprint_connections(const Record& pattern, std::size_t pads) {
    begin("InternalConnections");
    for (const auto& link : schematic_children(pattern, "InternalConnections", "IntCon")) {
        begin("IntCon");
        for (const auto& [binding, field] : {std::pair{"Pad1", "X"}, {"Pad2", "Y"}}) {
            const auto selected = link.get(binding);
            if (const auto* pad = std::get_if<Record>(&selected)) out.integer(static_cast<std::int64_t>(records_.ordinal(*pad)));
            else out.integer(output_ordinal(link, binding, field, pads, "ASC footprint"));
        }
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::footprint_users(const Record& pattern, bool cached) {
    begin("UserFields");
    for (const auto& user : schematic_children(pattern, "UserFields", "UserField")) {
        const auto name = user.text("Name");
        begin("UserField");
        text_value(!cached && name.find_first_not_of(u' ') == std::u16string::npos ? u"Untitled" : name, user);
        text_value(user.text("Value"), user); out.integer(user.integer("Type"));
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::local_groups(const Record& owner, std::string_view collection) {
    begin(collection);
    for (const auto& group : schematic_children(owner, collection, "pt")) {
        begin("pt"); out.boolean(group.boolean("Enabled")); out.integer(group.integer("Id"));
        real(group.number("X")); real(group.number("Y")); out.end();
    }
    out.end();
}

void SchematicAscEncoder::classification_rows(const Record& owner, std::string_view collection,
                                              std::string_view tag, std::string_view entry) {
    const auto categories = schematic_children(owner, collection, "CategoryType");
    begin(tag);
    count(categories.size());
    for (const auto& category : categories) {
        begin(entry);
        for (const auto field_name : {"Type", "SubType", "TypeIndex", "SubTypeIndex"}) scalar(category.get(field_name), category);
        out.end();
    }
    out.end_section();
}

void SchematicAscEncoder::footprint(const Record& pattern, bool refresh, bool cached) {
    if (optional_boolean(pattern, "Sided", false))
        notices.add("default-pad-side", "ASC omits the footprint default pad side.", pattern,
                    "Individual pad sides remain in the output.");
    for (const auto& [field, rule] : {std::pair{"RefDes", "footprint-reference-prefix"}, {"Datasheet", "footprint-datasheet"}})
        if ((!cached || std::string_view(field) != "Datasheet") && !std::get<std::u16string>(pattern.get(field, u"")).empty())
            notices.add(rule, "ASC omits this footprint field.", pattern, "The value stays in the model.");
    SchematicFootprintProjection view(pattern, refresh, records_, SchematicFootprintProjection::Frame::asc);
    view.measure_asc_extent();
    if (cached && view.pads.empty()) {
        const auto masks = {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"};
        if (std::ranges::any_of(masks, [&](auto name) { return pattern.integer(name) != 0; })
                || pattern.number("CustomSwell_New") != -1000. || pattern.number("CustomShrink_New") != -1000.)
            notices.add("cached-pad-defaults", "ASC stores cached mask and paste defaults on pad rows.", pattern,
                        "The padless footprint retains its defaults in the model.");
    }
    const auto groups = pattern.child_count("Pattern_Groups") ? pattern.child("Pattern_Groups").child_count("pt") : 0;
    const auto center = view.frame.center;
    begin("Pattern");
    text_value(pattern.text("Name"), pattern);
    field(pattern, "Type");
    if (cached) optional_text(pattern, "Datasheet");
    fields(pattern, {"VariableParameter1", "VariableParameter2", "VariableParameter3", "VariableParameter4"});
    if (!cached) {
        field(pattern, "VariableParameter5");
        footprint_connections(pattern, view.pads.size());
    }
    fields(pattern, {"Number1", "Number2", "Spacing1", "Spacing2"});
    if (cached) field(pattern, "VariableParameter5");
    fields(pattern, {"Spacing3", "LockProperties", "PatternOrientation"});
    value("Width", view.frame.width, pattern);
    value("Height", view.frame.height, pattern);
    fields(pattern, {"OriginCross", "OriginCircle", "OriginCommon", "OriginCourtyard", "Name_Description", "Name_Unique",
        "RecoveryCode", "RecoveryCode_Generator", "RecoveryCode_Model", "Pattern_Manufacturer", "PadCorner", "PadShape_X", "PadShape_Y",
        "PadWidth", "PadHeight", "PadShape"});
    if (!cached) field(pattern, "SurfacePad");
    fields(pattern, {"PadHole", "PadHoleH", "PadHoleType"});
    pad_terminals(pattern);
    if (!cached) fields(pattern, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State", "CustomSwell_New", "CustomShrink_New"});
    fields(pattern, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
    mask_segments(pattern);
    if (cached) field(pattern, "SurfacePad");
    value("OriginX", pattern.number("OriginX") - center.x, pattern);
    value("OriginY", pattern.number("OriginY") - center.y, pattern);
    if (!cached) footprint_users(pattern, false);
    physical_points("PadPoints", schematic_points(pattern, "PadPoints"));
    if (cached) footprint_connections(pattern, view.pads.size());
    local_groups(pattern, "Pattern_Groups");
    begin("Pads");
    for (std::size_t i = 0; i < view.pads.size(); ++i)
        if (cached || (i > 0 && i + 1 < view.pads.size())) footprint_pad(view, i, groups, cached ? &pattern : nullptr);
    out.end();
    begin("Shapes");
    for (std::size_t i = 0; i < view.drawings.size(); ++i) footprint_drawing(view, i, groups, cached);
    out.end();
    begin("Holes");
    for (std::size_t i = 0; i < view.holes.size(); ++i) {
        const auto& hole = view.holes[i];
        const bool interior = i > 0 && i + 1 < view.holes.size();
        begin("Hole"); out.boolean(hole.boolean("Enabled")); out.boolean(hole.boolean("Locked"));
        real(hole.number("X") - (interior ? center.x : 0.)); real(hole.number("Y") - (interior ? center.y : 0.));
        real(hole.number("Diam")); real(hole.number("HoleDiam")); out.integer(group_index(hole, groups)); out.end();
    }
    out.end();
    footprint_dimensions(pattern, view, groups);
    if (cached) footprint_users(pattern, true);
    footprint_model(pattern, cached, refresh);
    field(pattern, "Mounting");
    field(pattern, cached ? "CategoryName" : "Pattern_CategoryName", "Pattern_CategoryName");
    field(pattern, cached ? "CategoryIndex" : "Pattern_CategoryIndex", "Pattern_CategoryIndex");
    classification_rows(pattern, "Pattern_CategoryTypes", cached ? "CategoryTypes" : "Pattern_CategoryTypes",
                        cached ? "CategoryType" : "Pattern_Type");
    const auto names = schematic_children(pattern, "PossibleNames", "PossibleName");
    begin("PossibleNames"); count(names.size());
    for (const auto& name : names) value("PossibleName", name.get("Name"), name);
    out.end_section();
    out.end();
}

} // namespace diptrace::detail
