#include <diptrace/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace diptrace::text {
namespace {
#include "generated/vector_metrics.inc"

void finite(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("text layout requires finite values");
}
double result(double value) {
    if (!std::isfinite(value)) throw std::overflow_error("text layout exceeds finite coordinate range");
    return value;
}
// Independent of the process floating-point rounding mode; ties go to even.
double rounded(double value) {
    finite(value);
    if (std::abs(value) >= 0x1p52) return value;
    const auto lower = std::floor(value), fraction = value - lower;
    return lower + (fraction > .5 || (fraction == .5 && std::fmod(lower, 2) != 0) ? 1 : 0);
}
void validate(const Style& style) { finite(style.size); finite(style.width); finite(style.scale); }
void validate(const Drawing& drawing) {
    validate(drawing.style);
    finite(drawing.anchor.x); finite(drawing.anchor.y); finite(drawing.angle); finite(drawing.line_spacing);
}
double pen_width(const Style& style) {
    if (style.width > 0) return style.width;
    if (std::abs(style.width + 3) < .1) return style.size / 12;
    if (std::abs(style.width + 2) < .1) return style.size / 8.5;
    if (std::abs(style.width + 1) < .1) return style.size / 6;
    return .1;
}
double scaled_width(double width, double scale) {
    return rounded(result(scale * 100)) != 100 && width >= .0001 ? result(width * scale) : width;
}
}

VectorFont::VectorFont(std::span<const Advance> advances, double line_height, double unit_scale,
                       double unknown_advance, double mono_advance, double mono_line_height)
    : advances_(advances), line_height_(line_height), unit_scale_(unit_scale), unknown_advance_(unknown_advance),
      mono_advance_(mono_advance), mono_line_height_(mono_line_height) {
    for (const auto value : {line_height, unit_scale, unknown_advance, mono_advance, mono_line_height}) finite(value);
    for (std::size_t i = 0; i < advances.size(); ++i) {
        finite(advances[i].width);
        if (i && advances[i - 1].character >= advances[i].character)
            throw std::invalid_argument("vector advances must have unique sorted character codes");
    }
}
Metrics VectorFont::measure(std::u16string_view value, double size, double spacing, bool monospaced) const {
    finite(size); finite(spacing);
    double unit = result(size * unit_scale_);
    if (std::abs(unit) < .0001) unit = .5;
    const auto gap = result(spacing / unit);
    double position = 0;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto character = value[i];
        if (character == u'~') {
            if (i + 1 == value.size() || value[i + 1] != character) continue;
            ++i;
        }
        if (monospaced) position += mono_advance_ + gap;
        else {
            const auto found = std::lower_bound(advances_.begin(), advances_.end(), character,
                [](const Advance& item, char16_t code) { return item.character < code; });
            if (found != advances_.end() && found->character == character) {
                position += found->width; position += gap;
            } else { position += gap; position += unknown_advance_; }
        }
    }
    return {result((position - gap) * unit), result((monospaced ? mono_line_height_ : line_height_) * unit)};
}
const VectorFont& builtin_vector_font(VectorProfile profile) {
    static const VectorFont earlier(vector_advances, vector_line_height, vector_unit_scale, vector_unknown_advance,
                                    vector_mono_advance, vector_mono_line_height);
    static const VectorFont current(vector_advances, vector_current_line_height, vector_unit_scale, vector_unknown_advance,
                                    vector_mono_advance, vector_mono_line_height);
    return profile == VectorProfile::current ? current : earlier;
}
std::u16string visible_text(std::u16string_view value) {
    std::u16string output;
    output.reserve(value.size());
    bool marker = false;
    for (auto character : value) {
        if (character == u'~' && !marker) marker = true;
        else { output.push_back(character); marker = false; }
    }
    return output;
}
geometry::Bounds aligned_box(geometry::Point anchor, Metrics size, int horizontal, int vertical, double angle) {
    for (auto value : {anchor.x, anchor.y, size.width, size.height, angle}) finite(value);
    const auto dx = horizontal > 0 ? -size.width : horizontal < 0 ? 0 : -size.width / 2;
    const auto dy = vertical > 0 ? -size.height : vertical < 0 ? 0 : -size.height / 2;
    const auto origin = geometry::transform({dx, dy}, anchor, angle);
    const auto across = geometry::transform({size.width, 0}, {0, 0}, angle);
    const auto down = geometry::transform({0, size.height}, {0, 0}, angle);
    const std::array points{origin, geometry::Point{result(origin.x + across.x), result(origin.y + across.y)},
        geometry::Point{result(origin.x + across.x + down.x), result(origin.y + across.y + down.y)},
        geometry::Point{result(origin.x + down.x), result(origin.y + down.y)}};
    return *geometry::point_bounds(points);
}
Layout::Layout(std::shared_ptr<const SystemFontMetrics> system, double resolution, double font_scale)
    : Layout(std::move(system), builtin_vector_font(), resolution, font_scale) {
    explicit_vector_ = false;
}
Layout::Layout(std::shared_ptr<const SystemFontMetrics> system, const VectorFont& vector, double resolution, double font_scale)
    : system_(std::move(system)), vector_(vector), resolution_(resolution), font_scale_(font_scale) {
    finite(resolution); finite(font_scale);
    if (resolution <= 0 || font_scale <= 0) throw std::invalid_argument("text resolution and font scale must be positive");
}
Layout Layout::with_default_vector(VectorProfile profile) const {
    auto layout = *this;
    if (!explicit_vector_) layout.vector_ = builtin_vector_font(profile);
    return layout;
}
double Layout::point_size(double size, double divisor) const {
    finite(divisor);
    if (divisor <= 0) throw std::invalid_argument("text point-size divisor must be positive");
    return std::max(1., rounded(result(size * resolution_ / divisor * font_scale_)));
}
Metrics Layout::system_measure(std::u16string_view value, std::u16string_view family, double size) const {
    if (!system_) throw std::runtime_error("system text requires a font measurement provider");
    const auto measured = system_->measure(value, family, size);
    if (!std::isfinite(measured.width) || !std::isfinite(measured.height) || measured.width < 0 || measured.height < 0)
        throw std::runtime_error("font measurement provider returned invalid dimensions");
    return measured;
}
Metrics Layout::marking(std::u16string_view value, const Style& style, double point_size_divisor) const {
    validate(style);
    if (style.vector) {
        const auto pen = pen_width(style);
        const auto measured = vector_.measure(value, style.size / 1.3, pen * 2, style.monospaced);
        return {result(scaled_width(measured.width, style.scale) + pen), result(measured.height + pen)};
    }
    const auto measured = system_measure(value, style.family, point_size(style.size, point_size_divisor));
    return {result(measured.width / resolution_), result(measured.height / resolution_)};
}
Metrics Layout::pin_name(std::u16string_view value, const Style& style) const {
    if (!style.vector) throw std::invalid_argument("pin-name measurement requires a vector style");
    auto measured = marking(value, style);
    measured.width = std::max(0., measured.width);
    return measured;
}
geometry::Bounds Layout::vector_bounds(const Drawing& drawing, bool legacy) const {
    validate(drawing);
    if (!drawing.style.vector) throw std::invalid_argument("vector layout requires a vector style");
    if (drawing.lines.empty()) return {drawing.anchor.x, drawing.anchor.y, drawing.anchor.x, drawing.anchor.y};
    Metrics box{0, 0};
    const auto count = legacy ? std::size_t{1} : drawing.lines.size();
    const auto pen = pen_width(drawing.style);
    for (std::size_t i = 0; i < count; ++i) {
        const auto measured = vector_.measure(drawing.lines[i], drawing.style.size / 1.3, pen * 2, drawing.style.monospaced);
        box.width = std::max(box.width, result(scaled_width(measured.width, drawing.style.scale) + pen));
        if (!i) box.height = result(measured.height + pen + (measured.height / 2.45 + pen) *
                                    (drawing.line_spacing + 1) * static_cast<double>(count - 1));
    }
    const auto angle = legacy ? result(rounded(drawing.angle / (std::numbers::pi / 2)) * (std::numbers::pi / 2)) : drawing.angle;
    return aligned_box(drawing.anchor, box, drawing.horizontal, drawing.vertical, angle);
}
geometry::Bounds Layout::legacy_pattern_bounds(const Drawing& drawing) const { return vector_bounds(drawing, true); }
geometry::Bounds Layout::bounds(const Drawing& drawing, DrawingKind kind) const {
    if (drawing.style.vector) return vector_bounds(drawing, false);
    validate(drawing);
    if (!system_) throw std::runtime_error("system text requires a font measurement provider");
    if (drawing.lines.empty()) return {drawing.anchor.x, drawing.anchor.y, drawing.anchor.x, drawing.anchor.y};
    const auto size = point_size(std::max(kind == DrawingKind::symbol ? 1. : .3, drawing.style.size), 1.2);
    double width = 0;
    for (const auto line : drawing.lines)
        width = std::max(width, system_measure(visible_text(line), drawing.style.family, size).width / resolution_);
    const auto sample = system_measure(u"s", drawing.style.family, size);
    const auto advance = sample.height / 2.1 / resolution_ * (drawing.line_spacing + 1);
    std::optional<std::u16string_view> last;
    if (kind == DrawingKind::symbol) last = drawing.lines.back();
    else for (auto i = drawing.lines.size(); i > 0; --i) {
        const auto line = drawing.lines[i - 1];
        if (line.find_first_not_of(u' ') != std::u16string_view::npos) { last = line; break; }
    }
    const auto height = last ? result(static_cast<double>(drawing.lines.size() - 1) * advance +
        system_measure(*last, drawing.style.family, size).height / resolution_) : 0;
    return aligned_box(drawing.anchor, {result(width), height}, drawing.horizontal, drawing.vertical, drawing.angle);
}
} // namespace diptrace::text
