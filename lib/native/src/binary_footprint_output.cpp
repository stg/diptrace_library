#include "binary_footprint_output.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/pattern.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace diptrace::detail {

std::int32_t BinaryFootprintOutput::integral(const Value& value) {
    if (const auto* i = std::get_if<std::int64_t>(&value)) {
        if (*i < -1'000'000 || *i > 1'000'000) throw std::invalid_argument("Binary library integer exceeds its wire range");
        return static_cast<std::int32_t>(*i);
    }
    if (const auto* n = std::get_if<double>(&value); n && std::isfinite(*n) && std::trunc(*n) == *n && *n >= -1'000'000 && *n <= 1'000'000)
        return static_cast<std::int32_t>(*n);
    throw std::invalid_argument("Binary library integer requires an integral value");
}

BinaryFootprintOutput::BinaryFootprintOutput(const Diagnostics& diagnostics, std::string_view format,
        const text::Layout* text_layout, bool links, bool fonts, std::ostream* stream)
    : out(stream), extended_fonts(fonts), drawing_pad_links(links),
      layout((text_layout ? *text_layout : text::Layout{}).with_default_vector(
          fonts ? text::VectorProfile::current : text::VectorProfile::earlier)),
      notices(diagnostics, format), defaults_(pattern::new_library()),
      pad_boundary_(defaults_.create(pattern::new_pad())),
      drawing_boundary_(defaults_.create(pattern::new_drawing(0))),
      empty_model_(defaults_.create(pattern::new_pattern()).child("Model3D")) {}

void BinaryFootprintOutput::write_revision_token() {
    const auto nonce = static_cast<std::uint32_t>(std::random_device{}());
    const std::array word{static_cast<std::uint8_t>(nonce), static_cast<std::uint8_t>(nonce >> 8),
        static_cast<std::uint8_t>(nonce >> 16), static_cast<std::uint8_t>(nonce >> 24)};
    out.bytes(word);
}

LibraryFrame BinaryFootprintOutput::footprint_frame(const Record& pattern) {
    origin_ = {pattern.number("OriginX"), pattern.number("OriginY")};
    const auto body = standalone_binary_footprint_bounds(pattern, origin_);
    if (!body) {
        origin_ = {};
        center_ticks_ = {};
        return {};
    }
    // Quantize relative to the authored origin once. Center the saved body
    // by whole ticks, so recentering on import cannot move a half-tick point.
    const auto midpoint = body->center();
    center_ticks_ = {four_decimal_units(midpoint.x), four_decimal_units(midpoint.y)};
    return {{}, std::max(.0001, round_four_decimals(body->width())),
                std::max(.0001, round_four_decimals(body->height()))};
}

double BinaryFootprintOutput::position(double value, bool x) const {
    const auto ticks = four_decimal_units(value - (x ? origin_.x : origin_.y));
    return static_cast<double>(ticks - center_ticks_[x ? 0 : 1]) / 10'000.;
}

void BinaryFootprintOutput::notice(std::string_view rule, std::string_view message, const Record& record, std::string_view recoverability,
            Severity severity) { notices.add(rule, message, record, recoverability, severity); }
double BinaryFootprintOutput::number(const Record& r, std::string_view name, double fallback) const { return r.has(name) ? r.number(name) : fallback; }
bool BinaryFootprintOutput::boolean(const Record& r, std::string_view name, bool fallback) const { return r.has(name) ? r.boolean(name) : fallback; }
std::int64_t BinaryFootprintOutput::integer(const Record& r, std::string_view name, std::int64_t fallback) const { return r.has(name) ? r.integer(name) : fallback; }
void BinaryFootprintOutput::integers(const Record& r, std::initializer_list<std::string_view> names) { for (const auto name : names) out.integer(integral(r.get(name))); }
void BinaryFootprintOutput::numbers(const Record& r, std::initializer_list<std::string_view> names) { for (const auto name : names) out.number(r.number(name)); }
void BinaryFootprintOutput::flags(const Record& r, std::initializer_list<std::string_view> names) { for (const auto name : names) out.boolean(r.boolean(name)); }
void BinaryFootprintOutput::texts(const Record& r, std::initializer_list<std::string_view> names) { for (const auto name : names) out.text(r.text(name)); }
void BinaryFootprintOutput::count(std::size_t n) { if (n > max_array_count) throw std::length_error("Binary library collection exceeds its count range"); out.integer(static_cast<std::int32_t>(n)); }
void BinaryFootprintOutput::optional_text(const Record& r, std::string_view name) { out.text(r.has(name) ? r.text(name) : std::u16string{}); }
void BinaryFootprintOutput::points(const Record& r, std::string_view kind, bool shifted) {
    const auto collection = r.child_count(kind) ? std::optional<Record>{r.child(kind)} : std::nullopt;
    count(collection ? collection->child_count("pt") : 0);
    if (collection) for (const auto& p : collection->children("pt")) {
        const auto x = p.number("X"), y = p.number("Y");
        out.number(shifted ? position(x, true) : x); out.number(shifted ? position(y, false) : y);
    }
}
void BinaryFootprintOutput::text_lines(const Record& r) {
    const auto lines = r.child_count("TextLine") ? std::optional{r.child("TextLine")} : std::nullopt;
    count(lines ? lines->child_count("pt") : 0);
    if (lines) for (const auto& line : lines->children("pt")) out.text(line.text("Text"));
}
namespace {
void physical_count(wire::Writer& out, std::size_t value) {
    if (value > 1'000'000) throw std::length_error("Binary footprint array exceeds its count range");
    out.integer(static_cast<std::int32_t>(value));
}
}

void write_binary_pad_terminals(wire::Writer& out, const Record& owner) {
    physical_count(out, owner.child_count("PadTerminal"));
    for (const auto& terminal : owner.children("PadTerminal")) {
        const auto type = terminal.number("Type");
        if (type < -1'000'000 || type > 1'000'000 || std::trunc(type) != type)
            throw std::invalid_argument("Binary terminal type exceeds its wire range");
        out.integer(static_cast<std::int32_t>(type));
        for (const auto field : {"X", "Y", "Angle", "ShapeWidth", "ShapeHeight", "ShapeCorner"})
            out.number(terminal.number(field));
        const auto points = terminal.child_count("ShapePoints") ? terminal.child("ShapePoints").children("pt")
            : std::vector<Record>{};
        physical_count(out, points.size());
        for (const auto& point : points) {
            out.number(point.number("X"));
            out.number(point.number("Y"));
        }
    }
}

void write_binary_paste_segments(wire::Writer& out, const Record& owner) {
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        const auto rows = owner.child_count(name) ? owner.child(name).children("pt") : std::vector<Record>{};
        physical_count(out, rows.size());
        for (const auto& segment : rows)
            for (const auto field : {"X1", "Y1", "X2", "Y2"}) out.number(segment.number(field));
    }
}

void BinaryFootprintOutput::terminals(const Record& r) { write_binary_pad_terminals(out, r); }
void BinaryFootprintOutput::segments(const Record& r) { write_binary_paste_segments(out, r); }

int BinaryFootprintOutput::link(const Record& r, std::string_view name, int offset,
                                std::optional<std::size_t> emitted_targets) {
    return integral(Value{detail::local_position(notices, r, name, offset, emitted_targets, 1'000'000)});
}
void BinaryFootprintOutput::pad(const Record& p, int index) {
    const auto x = p.number("X"), y = p.number("Y");
    out.integer(index); out.number(index < 0 ? x : position(x, true)); out.number(index < 0 ? y : position(y, false));
    texts(p, {"StringNumber", "Name"}); numbers(p, {"PadWidth_New", "PadHeight_New", "PadHole", "PadHoleH"});
    out.integer(integral(p.get("PadHoleType"))); out.boolean(p.boolean("SurfacePad")); out.integer(integral(p.get("PadShape_New")));
    out.boolean(p.boolean("Standard")); points(p, "PadPoints_New"); flags(p, {"Locked", "Sided"});
    integers(p, {"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"}); numbers(p, {"CustomSwell_New", "CustomShrink_New"});
    out.integer(link(p, "Group", 0)); numbers(p, {"PadCorner", "PadAngle", "PadShape_X", "PadShape_Y"}); terminals(p);
    numbers(p, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"}); segments(p);
}
text::Style BinaryFootprintOutput::style(const Record& r, std::u16string_view family) const {
    return detail::library_text_style(r, family, extended_fonts, extended_fonts);
}
std::optional<geometry::Bounds> BinaryFootprintOutput::text_bounds(const Record& shape, const void* state) {
    const auto& self = *static_cast<const BinaryFootprintOutput*>(state);
    const auto family = shape.has("FontName") ? shape.text("FontName") : std::u16string{};
    const auto selected = self.style(shape, family);
    return detail::drawing_text_bounds(shape, self.layout, text::DrawingKind::footprint, false, &selected);
}
void BinaryFootprintOutput::font_adaptation(const Record& r) {
    detail::report_font_projection(notices, r, extended_fonts, extended_fonts);
}
void BinaryFootprintOutput::font_extension(const Record& r) { if (extended_fonts) { out.boolean(boolean(r, "FontMono", false)); out.number(number(r, "FontSize", 6)); } }
void BinaryFootprintOutput::drawing(const Record& r, const LibraryFootprintSlots& slots) {
    const bool text = r.integer("Type") == 7;
    out.integer(integral(r.get("Type"))); out.boolean(r.boolean("Locked")); out.integer(integral(r.get("Layer")));
    out.text(text && r.has("FontName") ? r.text("FontName") : std::u16string{});
    out.boolean(text ? boolean(r, "VectorFont", true) : true);
    out.integer(integral(Value{detail::round_integral(text ? number(r, "FontSize", 6) : 6)}));
    out.number(text ? number(r, "FontScale", 1) : 1); out.number(text ? number(r, "FontWidth", -1) : -1);
    out.integer(integral(Value{text ? integer(r, "TextShow", 0) : std::int64_t{0}}));
    out.number(text ? .3 : number(r, "Width", .3)); points(r, "Points_New", true);
    out.number(text ? number(r, "TextAngle", 0) : 0);
    for (const auto name : {"TextHorz", "TextVert", "TextAlign"}) out.integer(integral(Value{text ? integer(r, name, 0) : std::int64_t{0}}));
    out.number(text ? number(r, "LineSpacing", 1.2) : 1.2);
    text_lines(r);
    out.boolean(r.boolean("AllLayers")); out.integer(link(r, "Group", 0));
    const auto pad_id = slots.position(link(r, "Pad", 1));
    if (drawing_pad_links) out.integer(integral(Value{std::max<std::int64_t>(0, pad_id)}));
    else if (pad_id >= 0) notice("drawing-pad-reference", "This binary revision omits drawing-to-pad associations.", r,
        "the source association remains unchanged");
    font_adaptation(r);
    if (text) font_extension(r);
    else if (extended_fonts) { out.boolean(false); out.number(6); }
}
void BinaryFootprintOutput::dimension(const Record& r, const LibraryFootprintSlots& slots) {
    flags(r, {"Enabled", "Locked"}); out.integer(integral(r.get("Type")));
    for (const auto side : {"1", "2"})
        for (const auto value : detail::dimension_endpoint(notices, r, side, slots)) out.integer(integral(Value{value}));
    out.integer(integral(r.get("Layer")));
    for (const auto name : {"X1", "Y1", "X2", "Y2", "XD", "YD"}) out.number(position(r.number(name), name[0] == 'X'));
    out.number(r.number("ArrowSize")); out.integer(integral(r.get("Units"))); out.boolean(r.boolean("VectorFont")); out.text(r.text("FontName"));
    out.integer(integral(Value{detail::round_integral(r.number("FontSize"))})); numbers(r, {"FontScale", "FontWidth"});
    out.boolean(r.boolean("ShowUnits")); out.number(r.number("Angle")); integers(r, {"ExternalRadius", "PointerMode"}); out.text(r.text("PointerText"));
    out.integer(link(r, "Group", 0)); font_adaptation(r); font_extension(r);
}
void BinaryFootprintOutput::model(const Record& p) {
    const auto m = p.child_count("Model3D") ? p.child("Model3D") : empty_model_;
    optional_text(m, "Model3DFile");
    for (const auto name : {"Offset", "Rotate", "Zoom"}) numbers(m.child(name), {"X", "Y", "Z"});
    out.boolean(m.boolean("Mirror")); optional_text(m, "Model3DFile_Variable"); out.boolean(m.boolean("NoSearch")); out.integer(integral(m.get("Units")));
    out.number(position(m.number("IPC_XOff"), true)); out.number(position(m.number("IPC_YOff"), false)); out.number(m.number("AutoHeight"));
    color(m.integer("AutoColor"), m);
    out.integer(integral(m.get("Type"))); out.boolean(m.boolean("KeepPins"));
}

void BinaryFootprintOutput::color(std::int64_t value, const Record& record) {
    const auto rgb = binary_rgb(value);
    if (value != rgb) notice("color-rgb-range", "Binary RGB output projects the extended color.", record,
        "negative/sign-bit colors become black; positive colors retain low RGB bytes");
    out.color(rgb);
}

void BinaryFootprintOutput::physical_arrays(const Record& p, bool save_disabled_dimensions, const LibraryFootprintSlots& slots) {
    const auto pads = p.child_count("Pads") ? std::optional{p.child("Pads")} : std::nullopt;
    count((pads ? pads->child_count("Pad") : 0) + slots.reserved() + 2); pad(pad_boundary_, -1);
    int index = 1;
    if (pads) for (std::int64_t key = 1; const auto& row : pads->children("Pad")) {
        const auto position = slots.position(key++);
        while (index < position) {
            pad(pad_boundary_, -1);
            ++index;
        }
        pad(row, index++);
    }
    pad(pad_boundary_, -1);
    const auto shapes = p.child_count("Shapes") ? std::optional{p.child("Shapes")} : std::nullopt;
    count((shapes ? shapes->child_count("Shape") : 0) + slots.reserved(LibrarySlotKind::drawing) + 2);
    drawing(drawing_boundary_, slots);
    if (shapes) for (std::int64_t slot = 1, key = 1; const auto& row : shapes->children("Shape")) {
        const auto position = slots.position(key++, LibrarySlotKind::drawing);
        while (slot < position) {
            drawing(drawing_boundary_, slots);
            ++slot;
        }
        drawing(row, slots);
        ++slot;
    }
    drawing(drawing_boundary_, slots);
    const auto holes = p.child_count("Holes") ? std::optional{p.child("Holes")} : std::nullopt;
    const auto group_count = p.child_count("Pattern_Groups") ? p.child("Pattern_Groups").child_count("pt") : 0;
    count((holes ? holes->child_count("Hole") : 0) + slots.reserved(LibrarySlotKind::hole) + 2);
    const auto hole_boundary = [&] { out.boolean(false); for (int i = 0; i < 4; ++i) out.number(0); out.boolean(false); out.integer(-1); };
    hole_boundary(); if (holes) for (std::int64_t slot = 1, key = 1; const auto& row : holes->children("Hole")) {
        const auto destination = slots.position(key++, LibrarySlotKind::hole);
        while (slot < destination) {
            hole_boundary();
            ++slot;
        }
        out.boolean(row.boolean("Enabled")); out.number(position(row.number("X"), true)); out.number(position(row.number("Y"), false));
        numbers(row, {"Diam", "HoleDiam"}); out.boolean(row.boolean("Locked"));
        out.integer(integral(Value{local_position(notices, row, "Group", 0, group_count, 1'000'000)}));
        ++slot;
    } hole_boundary();
    if (!p.child_count("Dimensions")) { count(0); return; }
    const auto dimensions = p.child("Dimensions").children("Dimension");
    const auto included = [save_disabled_dimensions](const Record& row) {
        return save_disabled_dimensions || row.boolean("Enabled");
    };
    count(static_cast<std::size_t>(std::ranges::count_if(dimensions, included)));
    for (const auto& row : dimensions) {
        if (included(row)) dimension(row, slots);
        else notice("inactive-footprint-dimension", "This output omits a disabled footprint dimension.", row,
                    "The source dimension remains editable.");
    }
}

void BinaryFootprintOutput::physical_groups(const Record& p, bool translate_empty) {
    const auto groups = p.child_count("Pattern_Groups") ? std::optional{p.child("Pattern_Groups")} : std::nullopt;
    count(groups ? groups->child_count("pt") : 0);
    int index = 0;
    if (groups) for (const auto& group : groups->children("pt")) {
        const auto explicit_position = footprint_group_position(group);
        const auto bounds = explicit_position ? std::nullopt : footprint_group_bounds(group, text_bounds, this);
        const auto anchor = explicit_position.value_or(bounds ? bounds->center() : geometry::Point{0, 0});
        const auto occupied = explicit_position || bounds || translate_empty;
        out.boolean(group.boolean("Enabled"));
        out.integer(index++);
        out.number(occupied ? position(anchor.x, true) : 0.);
        out.number(occupied ? position(anchor.y, false) : 0.);
    }
}

void BinaryFootprintOutput::user_fields(const Record& owner) {
    const auto fields = owner.child_count("UserFields") ? std::optional{owner.child("UserFields")} : std::nullopt;
    count(fields ? fields->child_count("UserField") : 0);
    if (fields) for (const auto& field : fields->children("UserField")) {
        texts(field, {"Name", "Value"});
        integers(field, {"Type"});
    }
}
void BinaryFootprintOutput::classifications(const Record& owner, std::string_view name) {
    const auto rows = owner.child_count(name) ? std::optional{owner.child(name)} : std::nullopt;
    count(rows ? rows->child_count("CategoryType") : 0);
    if (rows) for (const auto& row : rows->children("CategoryType")) {
        texts(row, {"Type", "SubType"});
        integers(row, {"TypeIndex", "SubTypeIndex"});
    }
}
void BinaryFootprintOutput::possible_names(const Record& owner) {
    const auto rows = owner.child_count("PossibleNames") ? std::optional{owner.child("PossibleNames")} : std::nullopt;
    count(rows ? rows->child_count("PossibleName") : 0);
    if (rows) for (const auto& row : rows->children("PossibleName")) out.text(row.text("Name"));
}
void BinaryFootprintOutput::verification(const Record& owner) {
    const auto values = std::get<Tuple>(owner.get("Verification"));
    count(values.size());
    for (const auto& value : values) out.boolean(std::get<bool>(value));
}
void BinaryFootprintOutput::supplier(const std::optional<Record>& record) {
    for (const auto name : {"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"}) {
        if (record) optional_text(*record, name);
        else out.text(u"");
    }
}

} // namespace diptrace::detail
