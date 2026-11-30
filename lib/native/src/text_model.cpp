#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <numbers>
#include <stdexcept>

namespace diptrace::detail {
namespace {
struct CaseRange { std::uint32_t first, last, stride; std::int32_t shift; };
#include "generated/label_case.inc"

std::u16string lower(std::u16string_view name, bool omit_spaces) {
    std::u16string key;
    key.reserve(name.size());
    for (std::size_t i = 0; i != name.size(); ++i) {
        std::uint32_t point = name[i];
        if (omit_spaces && point == u' ') continue;
        if (point >= 0xd800 && point <= 0xdbff && i + 1 < name.size() && name[i + 1] >= 0xdc00 && name[i + 1] <= 0xdfff)
            point = 0x10000 + ((point - 0xd800) << 10) + (name[++i] - 0xdc00);
        const auto entry = std::ranges::lower_bound(label_case, point, {}, &CaseRange::last);
        if (entry != label_case.end() && point >= entry->first && (point - entry->first) % entry->stride == 0)
            point = static_cast<std::uint32_t>(static_cast<std::int32_t>(point) + entry->shift);
        if (point <= 0xffff) key.push_back(static_cast<char16_t>(point));
        else {
            point -= 0x10000;
            key.push_back(static_cast<char16_t>(0xd800 + (point >> 10)));
            key.push_back(static_cast<char16_t>(0xdc00 + (point & 0x3ff)));
        }
    }
    return key;
}

std::u16string finish_label(std::u16string key) {
    if (key.size() > 1 && (key.back() == u'\r' || key.back() == u'\n')) key.erase(key.size() - 2, 1);
    return key;
}
} // namespace

std::u16string lowercase_text(std::u16string_view text) { return lower(text, false); }
std::u16string label_lowercase(std::u16string_view text) { return finish_label(lower(text, false)); }
std::u16string user_field_label_key(std::u16string_view name) { return finish_label(lower(name, true)); }

std::optional<CaptionAnchor> legacy_caption_anchor(std::int64_t edge, geometry::Point shift, geometry::Point frame) {
    constexpr auto quarter = std::numbers::pi / 2.;
    const auto [x, y] = shift;
    const auto [width, height] = frame;
    switch (edge) {
    case 1: return height > width ? CaptionAnchor{{-y, -x}, 0, 0, quarter} : CaptionAnchor{{x, -y}, 0, 0, 0.};
    case 2: return CaptionAnchor{{x, -height / 2. - y}, 0, 1, 0.};
    case 3: return CaptionAnchor{{x, height / 2. + y}, 0, -1, 0.};
    case 4: return CaptionAnchor{{-width / 2. - y, -x}, 0, 1, quarter};
    case 5: return CaptionAnchor{{width / 2. + y, -x}, 0, -1, quarter};
    case 6: return CaptionAnchor{{width / 2. + x, -height / 2. - y}, -1, 1, 0.};
    default: return {};
    }
}

std::int64_t opposite_caption_edge(std::int64_t edge, std::int64_t fallback) {
    constexpr std::array<std::int64_t, 6> next{3, 3, 2, 5, 4, 3};
    return edge >= 1 && edge <= static_cast<std::int64_t>(next.size()) ? next[static_cast<std::size_t>(edge - 1)] : fallback;
}

geometry::Bounds drawing_text_bounds(const Record& shape, const text::Layout& layout,
                                     text::DrawingKind kind, bool legacy_pattern, const text::Style* style_override,
                                     std::optional<double> angle_override) {
    const auto expected = kind == text::DrawingKind::footprint ? 7 : 10;
    if (shape.integer("Type") != expected) throw std::invalid_argument("text layout requires a text drawing of the expected kind");
    const auto points = shape.child("Points_New");
    if (!points.child_count("pt")) throw std::invalid_argument("text requires an authored anchor point");
    const auto point = points.child("pt");
    const auto rows = shape.child("TextLine").children("pt");
    std::vector<std::u16string> strings;
    strings.reserve(rows.size());
    for (const auto& row : rows) strings.push_back(row.text("Text"));
    std::vector<std::u16string_view> lines;
    lines.reserve(strings.size());
    for (const auto& line : strings) lines.push_back(line);
    const auto family = shape.has("FontName") ? shape.text("FontName") : std::u16string{};
    text::Drawing drawing;
    drawing.anchor = {point.number("X"), point.number("Y")};
    drawing.lines = lines;
    drawing.style = style_override ? *style_override : text::Style{shape.number("FontSize"), shape.number("FontWidth"), shape.number("FontScale"),
        shape.has("FontMono") && shape.boolean("FontMono"), shape.boolean("VectorFont"), family};
    if (angle_override) drawing.angle = *angle_override;
    else if (!style_override || shape.has("TextAngle")) drawing.angle = shape.number("TextAngle");
    drawing.line_spacing = style_override && !shape.has("LineSpacing") ? 1.2 : shape.number("LineSpacing");
    // Alignment is sign-based. Avoid narrowing arbitrary valid integer codes.
    const auto horizontal = style_override && !shape.has("TextHorz") ? 0 : shape.integer("TextHorz");
    const auto vertical = style_override && !shape.has("TextVert") ? 0 : shape.integer("TextVert");
    drawing.horizontal = (horizontal > 0) - (horizontal < 0);
    drawing.vertical = (vertical > 0) - (vertical < 0);
    return legacy_pattern ? layout.legacy_pattern_bounds(drawing) : layout.bounds(drawing, kind);
}
std::optional<geometry::Bounds> footprint_text_bounds(const Record& shape) {
    static const text::Layout layout({}, text::builtin_vector_font(text::VectorProfile::current));
    return drawing_text_bounds(shape, layout, text::DrawingKind::footprint);
}
} // namespace diptrace::detail
