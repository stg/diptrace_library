#pragma once

#include <diptrace/record.hpp>
#include <diptrace/text.hpp>

namespace diptrace::detail {

std::u16string lowercase_text(std::u16string_view text);
std::u16string label_lowercase(std::u16string_view text);
std::u16string user_field_label_key(std::u16string_view name);

struct CaptionAnchor {
    geometry::Point position;
    int horizontal, vertical;
    double angle;
};
std::optional<CaptionAnchor> legacy_caption_anchor(std::int64_t edge, geometry::Point shift, geometry::Point frame);
std::int64_t opposite_caption_edge(std::int64_t edge, std::int64_t fallback);

// Layout reads current named fields; it never stores a second text box in the
// record. All families can use the same provider with their drawing kind.
geometry::Bounds drawing_text_bounds(const Record& shape, const text::Layout& layout,
                                     text::DrawingKind kind, bool legacy_pattern = false,
                                     const text::Style* style_override = nullptr, std::optional<double> angle_override = {});
std::optional<geometry::Bounds> footprint_text_bounds(const Record& shape);

} // namespace diptrace::detail
