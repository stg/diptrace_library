#include "asc_footprint_output.hpp"

#include <diptrace/detail/asc_pad.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/pattern.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace diptrace::detail {

AscFootprintOutput::AscFootprintOutput(const asc::OutputContext& options, bool current, bool attached, std::ostream* stream)
    : AscFieldOutput(options.encoding, options.diagnostics, stream), current_fields(current), attached_(attached),
      layout(options.text_layout ? *options.text_layout : text::Layout({}, text::builtin_vector_font(
          current ? text::VectorProfile::current : text::VectorProfile::earlier))),
      line_width_(options.line_width), defaults_(pattern::new_library()), empty_footprint_(defaults_.create(pattern::new_pattern())),
      pad_boundary_(defaults_.create(pattern::new_pad())), drawing_boundary_(defaults_.create(pattern::new_drawing(0))) {}

double AscFootprintOutput::number(const Record& record, std::string_view name, double fallback) { return detail::optional_number(record, name, fallback); }
std::int64_t AscFootprintOutput::integer(const Record& record, std::string_view name, std::int64_t fallback) { return detail::optional_integer(record, name, fallback); }
bool AscFootprintOutput::boolean(const Record& record, std::string_view name, bool fallback) { return detail::optional_boolean(record, name, fallback); }
std::vector<geometry::Point> AscFootprintOutput::points(const Record& record, std::string_view kind, bool shifted) const {
    std::vector<geometry::Point> result;
    if (!record.child_count(kind)) return result;
    const auto collection = record.child(kind);
    result.reserve(collection.child_count("pt"));
    for (const auto& point : collection.children("pt")) result.push_back({
        point.number("X") - (shifted ? frame.center.x : 0), point.number("Y") - (shifted ? frame.center.y : 0)});
    return result;
}
void AscFootprintOutput::point_rows(std::string_view name, std::span<const geometry::Point> data, bool counted, bool normalized) {
    out.begin(name); if (counted) count(data.size());
    for (const auto point : data) {
        out.begin("pt"); real(point.x / (normalized ? frame.width : 1)); real(point.y / (normalized ? frame.height : 1)); out.end();
    }
    out.end();
}
void AscFootprintOutput::point_rows(const Record& record, std::string_view kind, bool counted) { point_rows(kind, points(record, kind), counted); }
void AscFootprintOutput::masks(const Record& owner) {
    fields(owner, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
    mask_segments(owner);
}
void AscFootprintOutput::pad(const Record& pad, std::int64_t index, bool active) {
    const auto shape = pad.integer("PadShape_New"); const auto angle = pad.number("PadAngle");
    const auto reduced = std::remainder(angle, 2 * std::numbers::pi);
    const auto inverted = std::abs(reduced) >= .001 && std::abs(std::abs(reduced) - std::numbers::pi) >= .001;
    const auto modern = points(pad, "PadPoints_New");
    detail::PadContour legacy{shape, pad.number("PadWidth_New"), pad.number("PadHeight_New"), modern};
    if (std::fmod(detail::round_integral(reduced * 180 / std::numbers::pi), 90) != 0 || shape >= 3 ||
            (shape == 2 && pad.number("PadCorner") != 0))
        legacy = detail::asc_pad_contour(shape, legacy.width, legacy.height, pad.number("PadCorner"), modern,
            reduced - (inverted ? std::numbers::pi / 2 : 0));
    out.begin("Pad"); out.integer(index); text_value(pad.text("StringNumber"), pad); text_value(pad.text("Name"), pad);
    const auto shift = active ? frame.center : geometry::Point{0, 0};
    real(pad.number("X") - shift.x); real(pad.number("Y") - shift.y);
    const auto number = active ? index : -1;
    value("Number", Value{shape == 20 ? std::int64_t{-1} : number}, pad);
    value("Number_New", Value{number}, pad);
    value("Inverted", Value{inverted}, pad); fields(pad, {"Locked", "Sided"});
    const std::array<std::string_view, 4> mask_names{"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"};
    std::array<std::int64_t, 4> states{};
    for (std::size_t i = 0; i < mask_names.size(); ++i) states[i] = mask_state(pad, mask_names[i]);
    value("CustomSwell", Value{states[0] == 3 || states[1] == 3 ? -1000. : pad.number("CustomSwell_New")}, pad);
    value("CustomShrink", Value{states[2] == 3 || states[3] == 3 ? -1000. : pad.number("CustomShrink_New")}, pad);
    fields(pad, {"CustomSwell_New", "CustomShrink_New"});
    value("PadWidth", Value{legacy.width}, pad); value("PadHeight", Value{legacy.height}, pad);
    fields(pad, {"PadHole", "PadHoleH", "PadHoleType", "SurfacePad"}); value("PadShape", Value{legacy.shape}, pad);
    fields(pad, {"PadShape_New", "PadAngle", "PadShape_X", "PadShape_Y", "PadCorner", "PadWidth_New", "PadHeight_New"});
    value("Group", Value{detail::local_position(notices, pad, "Group", 0)}, pad);
    const auto standard = pad.boolean("Standard") && std::abs(angle) < .001;
    value("Standard", Value{standard}, pad);
    if (standard != pad.boolean("Standard")) notices.add("rotated-default-pad", "ASC represents a rotated default pad with explicit physical settings.", pad,
        "binary loading can reconstruct default-style membership", Severity::info);
    point_rows(attached_ ? "Point" : "Points", legacy.points);
    if (active || !modern.empty()) point_rows("PadPoints_New", modern);
    pad_terminals(pad); masks(pad); out.end();
}
std::vector<std::u16string> AscFootprintOutput::text_lines(const Record& shape) const {
    std::vector<std::u16string> result;
    if (shape.child_count("TextLine")) for (const auto& line : shape.child("TextLine").children("pt")) result.push_back(project(line.text("Text"), line));
    return result;
}
geometry::Bounds AscFootprintOutput::text_bounds(const Record& shape, bool legacy, text::DrawingKind kind) const {
    const auto source = points(shape, "Points_New", true);
    if (source.empty()) throw std::invalid_argument("ASC text requires an authored anchor");
    const auto family = project(shape.has("FontName") ? shape.text("FontName") : std::u16string{}, shape);
    auto style = detail::library_text_style(shape, family, current_fields, false);
    style.size = detail::round_four_decimals(style.size); style.width = detail::round_four_decimals(style.width); style.scale = detail::round_four_decimals(style.scale);
    const auto strings = text_lines(shape);
    std::vector<std::u16string_view> lines; lines.reserve(strings.size()); for (const auto& string : strings) lines.push_back(string);
    text::Drawing drawing;
    drawing.anchor = {detail::round_four_decimals(source[0].x), detail::round_four_decimals(source[0].y)};
    drawing.lines = lines; drawing.style = style;
    drawing.angle = detail::round_four_decimals(number(shape, "TextAngle", 0)); drawing.line_spacing = detail::round_four_decimals(number(shape, "LineSpacing", 1.2));
    const auto h = integer(shape, "TextHorz", 0), v = integer(shape, "TextVert", 0);
    drawing.horizontal = (h > 0) - (h < 0); drawing.vertical = (v > 0) - (v < 0);
    return legacy && style.vector ? layout.legacy_pattern_bounds(drawing) : layout.bounds(drawing, kind);
}
void AscFootprintOutput::drawing(const Record& shape) {
    const auto kind = shape.integer("Type"), layer = shape.integer("Layer"); const bool is_text = kind == 7;
    const auto source = points(shape, "Points_New", true);
    std::vector<geometry::Point> corners;
    if (is_text) {
        const auto bounds = text_bounds(shape, true);
        corners = {{bounds.left, bounds.top}, {bounds.right, bounds.bottom}};
    } else corners.assign(source.begin(), source.begin() + static_cast<std::ptrdiff_t>(std::min(std::size_t{3}, source.size() > 1 ? source.size() : 0)));
    std::array<double, 6> compatibility{};
    for (std::size_t i = 0; i < corners.size(); ++i) { compatibility[i * 2] = corners[i].x / frame.width; compatibility[i * 2 + 1] = corners[i].y / frame.height; }
    const auto legacy_layer = layer == 16 || layer == 18 || layer == 20 ? 1 : layer == 17 || layer == 19 || layer == 21 ? 6 : layer > 14 ? 1 : layer;
    const auto width = number(shape, "Width", .3);
    const auto effective_width = width < 0 ? (line_width_ ? line_width_(layer) : .3) : width;
    if (!std::isfinite(effective_width) || effective_width < 0) throw std::invalid_argument("ASC fallback line width must be finite and nonnegative");
    const auto lines = text_lines(shape);
    const auto family = shape.has("FontName") ? shape.text("FontName") : std::u16string{};
    const auto style = detail::library_text_style(shape, family, current_fields, false);
    out.begin("Shape"); out.integer(kind); out.boolean(shape.boolean("Locked")); out.integer(legacy_layer);
    for (const auto coordinate : compatibility) real(coordinate);
    out.text(lines.empty() ? std::u16string_view{} : std::u16string_view{lines.front()}); text_value(family, shape);
    out.boolean(style.vector); real(style.size); real(style.scale); real(style.width);
    const auto angle = number(shape, "TextAngle", 0);
    if (attached_) real(angle);
    else {
        auto quarter = std::fmod(round_integral(std::remainder(angle, 2 * std::numbers::pi) / (std::numbers::pi / 2)), 4);
        if (quarter < 0) quarter += 4;
        out.integer(static_cast<std::int64_t>(quarter));
    }
    real(effective_width); out.integer(integer(shape, "TextShow", 0)); out.end();
    if (!source.empty()) point_rows(attached_ ? "Point" : "Points", source, false, true);
    value("Width", Value{width}, shape); field(shape, "Layer");
    for (const auto name : {"TextHorz", "TextVert", "TextAlign"}) value(name, Value{integer(shape, name, 0)}, shape);
    value("LineSpacing", Value{number(shape, "LineSpacing", 1.2)}, shape); value("TextAngle", Value{number(shape, "TextAngle", 0)}, shape);
    if (!source.empty()) point_rows("Points_New", source);
    if (!lines.empty()) { out.begin("TextLines"); count(lines.size()); for (const auto& line : lines) { out.begin("pt"); out.text(line); out.end(); } out.end(); }
    field(shape, "AllLayers"); value("Group", Value{detail::local_position(notices, shape, "Group", 0)}, shape);
    if (!std::holds_alternative<Null>(shape.get("Pad"))) notices.add("drawing-pad-reference", "ASC omits drawing-to-pad associations.", shape,
        "the source association remains unchanged");
    detail::report_font_projection(notices, shape, current_fields, false);
}
void AscFootprintOutput::dimensions(const Record& pattern, const LibraryPadSlots& slots) {
    out.begin("Dimensions");
    if (pattern.child_count("Dimensions")) for (const auto& d : pattern.child("Dimensions").children("Dimension")) {
        out.begin("Dimension"); fields(d, {"Enabled", "Locked", "Type"});
        for (const auto side : {"1", "2"}) {
            const auto endpoint = detail::dimension_endpoint(notices, d, side, slots); std::size_t at = 0;
            for (const auto name : {"Connected", "Object", "SubObject", "Point"}) value(std::string(name) + side, Value{endpoint[at++]}, d);
        }
        field(d, "Layer");
        for (const auto name : {"X1", "Y1", "X2", "Y2", "XD", "YD"}) value(name, Value{d.number(name) - (name[0] == 'X' ? frame.center.x : frame.center.y)}, d);
        fields(d, {"ArrowSize", "Units", "VectorFont", "FontName"});
        value("FontSize", Value{current_fields ? d.number("FontSize") : detail::round_integral(d.number("FontSize"))}, d);
        fields(d, {"FontScale", "FontWidth", "ShowUnits", "Angle", "ExternalRadius", "PointerMode", "PointerText"});
        value("Group", Value{detail::local_position(notices, d, "Group", 0)}, d); out.end();
        detail::report_font_projection(notices, d, current_fields, false);
    }
    out.end();
}
void AscFootprintOutput::model(const Record& pattern) {
    const auto m = pattern.child_count("Model3D") ? pattern.child("Model3D") : empty_footprint_.child("Model3D");
    out.begin("Model3D"); optional_text(m, "Model3DFile"); optional_text(m, "Model3DFile_Variable");
    out.begin("pt");
    for (const auto name : {"Rotate", "Offset", "Zoom"}) for (const auto axis : {"X", "Y", "Z"}) real(m.child(name).number(axis));
    scalar(m.get("Mirror"), m); scalar(m.get("NoSearch"), m); scalar(m.get("Units"), m);
    real(m.number("IPC_XOff") - frame.center.x); real(m.number("IPC_YOff") - frame.center.y);
    for (const auto name : {"AutoHeight", "AutoColor", "Type", "KeepPins"}) scalar(m.get(name), m);
    out.end(); out.end();
}
void AscFootprintOutput::groups(const Record& pattern) {
    out.begin("Pattern_Groups");
    std::int64_t index = 0;
    if (pattern.child_count("Pattern_Groups")) for (const auto& group : pattern.child("Pattern_Groups").children("pt")) {
        // Current member selection; cached centers are calculated, not copied.
        std::optional<geometry::Bounds> bounds;
        for (const auto& use : group.incoming()) if (use.name == "Group") {
            const auto& member = use.source;
            if (member.has("Enabled") && !member.boolean("Enabled")) continue;
            std::optional<geometry::Bounds> box;
            if (member.kind() == "Shape" && member.integer("Type") == 7) box = text_bounds(member, false);
            else if (member.kind() == "Dimension") {
                const std::array points{geometry::Point{detail::round_four_decimals(member.number("X1") - frame.center.x), detail::round_four_decimals(member.number("Y1") - frame.center.y)},
                    geometry::Point{detail::round_four_decimals(member.number("X2") - frame.center.x), detail::round_four_decimals(member.number("Y2") - frame.center.y)},
                    geometry::Point{detail::round_four_decimals(member.number("XD") - frame.center.x), detail::round_four_decimals(member.number("YD") - frame.center.y)}};
                const auto physical = *geometry::point_bounds(points);
                box = geometry::Bounds{physical.left - 2, physical.top - 2, physical.right + 2, physical.bottom + 2};
            } else box = detail::footprint_object_bounds(member, {frame.center, detail::round_four_decimals});
            if (box) bounds = bounds ? bounds->united(*box) : box;
        }
        const auto center = bounds ? bounds->center() : geometry::Point{0, 0};
        out.begin("pt"); out.boolean(group.boolean("Enabled")); out.integer(index++); real(center.x); real(center.y); out.end();
    }
    out.end();
}
void AscFootprintOutput::layers(const Record& pattern, const LibraryPadSlots& slots) {
    out.begin("Layers");
    const std::array<std::string_view, 3> names{"Pads", "Shapes", "Holes"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        out.begin("Layer"); value("Enabled", Value{true}, pattern); value("Number", Value{static_cast<std::int64_t>(i)}, pattern);
        for (std::size_t j = i == 2 ? 2 : 0; j < names.size(); ++j) {
            out.begin(names[j]);
            if (i == j && pattern.child_count(names[j]))
                for (std::size_t index = 1; index <= pattern.child(names[j]).child_count(); ++index) {
                    out.begin("pt"); count(i == 0 ? static_cast<std::size_t>(slots.position(static_cast<std::int64_t>(index))) : index); out.end();
                }
            out.end();
        }
        out.end();
    }
    out.end();
}

void AscFootprintOutput::pads(const Record& pattern, const LibraryPadSlots& slots) {
    out.begin("Pads");
    if (attached_) pad(pad_boundary_, 0, false);
    std::int64_t index = 1;
    if (pattern.child_count("Pads"))
        for (std::int64_t key = 1; const auto& item : pattern.child("Pads").children("Pad")) {
            const auto position = slots.position(key++);
            while (index < position) pad(pad_boundary_, index++, false);
            pad(item, index++, true);
        }
    if (attached_) pad(pad_boundary_, index, false);
    out.end();
}

void AscFootprintOutput::drawings(const Record& pattern) {
    out.begin("Shapes");
    drawing(drawing_boundary_);
    if (pattern.child_count("Shapes"))
        for (const auto& shape : pattern.child("Shapes").children("Shape")) drawing(shape);
    drawing(drawing_boundary_);
    out.end();
}

void AscFootprintOutput::holes(const Record& pattern) {
    const auto boundary = [&] {
        out.begin("Hole"); out.boolean(false); out.boolean(false);
        for (int i = 0; i < 4; ++i) real(0);
        out.integer(-1); out.end();
    };
    out.begin("Holes");
    boundary();
    if (pattern.child_count("Holes")) for (const auto& hole : pattern.child("Holes").children("Hole")) {
        out.begin("Hole"); out.boolean(hole.boolean("Enabled")); out.boolean(hole.boolean("Locked"));
        real(hole.number("X") - frame.center.x); real(hole.number("Y") - frame.center.y);
        real(hole.number("Diam")); real(hole.number("HoleDiam"));
        out.integer(local_position(notices, hole, "Group", 0)); out.end();
    }
    boundary();
    out.end();
}

void AscFootprintOutput::user_fields(const Record& owner, bool include) {
    out.begin("UserFields");
    if (include && owner.child_count("UserFields"))
        for (const auto& row : owner.child("UserFields").children("UserField")) {
            out.begin("UserField");
            for (const auto name : {"Name", "Value", "Type"}) scalar(row.get(name), row);
            out.end();
        }
    out.end();
}

void AscFootprintOutput::classifications(const Record& owner, std::string_view name, std::string_view row_tag, bool include) {
    const auto rows = include && owner.child_count(name) ? std::optional{owner.child(name)} : std::nullopt;
    out.begin("CategoryTypes");
    count(rows ? rows->child_count("CategoryType") : 0);
    if (rows) for (const auto& row : rows->children("CategoryType")) {
        out.begin(row_tag);
        for (const auto field_name : {"Type", "SubType", "TypeIndex", "SubTypeIndex"}) scalar(row.get(field_name), row);
        out.end();
    }
    out.end_section();
}

void AscFootprintOutput::possible_names(const Record& owner) {
    const auto rows = owner.child_count("PossibleNames") ? std::optional{owner.child("PossibleNames")} : std::nullopt;
    out.begin("PossibleNames");
    count(rows ? rows->child_count("PossibleName") : 0);
    if (rows) for (const auto& row : rows->children("PossibleName")) {
        out.begin("PossibleName"); text_value(row.text("Name"), row); out.end();
    }
    out.end_section();
}

void AscFootprintOutput::verification(const Record& owner) {
    const auto flags = std::get<Tuple>(owner.get("Verification"));
    out.begin("Verification");
    for (const auto& flag : flags) scalar(flag, owner);
    out.end();
}

void AscFootprintOutput::suppliers(const Record& owner, bool include) {
    const auto row = include && owner.child_count("Suppliers") ? std::optional{owner.child("Suppliers")} : std::nullopt;
    out.begin("Suppliers");
    for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
        if (row) optional_text(*row, name);
        else value(name, Value{u""}, owner);
    }
    out.end();
}

} // namespace diptrace::detail
