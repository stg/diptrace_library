#pragma once

#include <diptrace/geometry.hpp>

#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace diptrace::text {

struct Metrics { double width, height; };
struct Advance { char16_t character; double width; };

// A small immutable measurement profile. The sorted advance span is borrowed:
// its storage must outlive this view. No contours or font-file data are held.
class VectorFont {
public:
    VectorFont(std::span<const Advance> advances, double line_height = 1.492,
               double unit_scale = 1.095, double unknown_advance = .6,
               double mono_advance = .606, double mono_line_height = 1.618);
    [[nodiscard]] Metrics measure(std::u16string_view value, double size = 1,
                                  double spacing = 0, bool monospaced = false) const;
private:
    std::span<const Advance> advances_;
    double line_height_, unit_scale_, unknown_advance_, mono_advance_, mono_line_height_;
};

enum class VectorProfile { earlier, current };
[[nodiscard]] const VectorFont& builtin_vector_font(VectorProfile profile = VectorProfile::earlier);
[[nodiscard]] std::u16string visible_text(std::u16string_view value);

struct Style {
    double size = 2, width = -2, scale = 1;
    bool monospaced = false, vector = true;
    std::u16string_view family = {};
};
struct Drawing {
    geometry::Point anchor = {0, 0};
    std::span<const std::u16string_view> lines = {};
    Style style;
    double angle = 0, line_spacing = 0;
    int horizontal = 0, vertical = 0; // negative/start, zero/center, positive/end
};

// Measurements return pixels for an explicit point size and provider DPI.
// A portable font service or an application-supplied C++ provider can serve
// every document family through this interface.
class SystemFontMetrics {
public:
    virtual ~SystemFontMetrics() = default;
    [[nodiscard]] virtual Metrics measure(std::u16string_view value,
                                          std::u16string_view family, double point_size) const = 0;
};
enum class DrawingKind { footprint, symbol };

class Layout {
public:
    explicit Layout(std::shared_ptr<const SystemFontMetrics> system = {},
                    double resolution = 10, double font_scale = 1);
    Layout(std::shared_ptr<const SystemFontMetrics> system, const VectorFont& vector,
           double resolution = 10, double font_scale = 1);
    // A receiving format may select a built-in profile without replacing an explicit vector font.
    [[nodiscard]] Layout with_default_vector(VectorProfile profile) const;
    [[nodiscard]] geometry::Bounds bounds(const Drawing& drawing, DrawingKind kind) const;
    // Older footprint ASC boxes use just the first line and quarter-turn angle.
    // This is an output projection; it does not change authored text or angle.
    [[nodiscard]] geometry::Bounds legacy_pattern_bounds(const Drawing& drawing) const;
    [[nodiscard]] Metrics marking(std::u16string_view value, const Style& style,
                                  double point_size_divisor = 1.2) const;
    [[nodiscard]] Metrics pin_name(std::u16string_view value, const Style& style) const;
    [[nodiscard]] bool has_system_fonts() const noexcept { return static_cast<bool>(system_); }
private:
    std::shared_ptr<const SystemFontMetrics> system_;
    VectorFont vector_;
    double resolution_, font_scale_;
    bool explicit_vector_ = true;
    [[nodiscard]] geometry::Bounds vector_bounds(const Drawing& drawing, bool legacy) const;
    [[nodiscard]] double point_size(double size, double divisor) const;
    [[nodiscard]] Metrics system_measure(std::u16string_view value, std::u16string_view family, double size) const;
};

// The result is an axis-aligned physical envelope, computed from rotated edges
// using exact cardinal matrices. It is not a second stored text geometry.
[[nodiscard]] geometry::Bounds aligned_box(geometry::Point anchor, Metrics size,
                                           int horizontal, int vertical, double angle);

} // namespace diptrace::text
