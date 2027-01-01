#pragma once

#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <array>
#include <numbers>
#include <optional>
#include <span>

namespace diptrace::detail {

inline constexpr std::array pcb_marking_labels{"RefDes", "Name", "Value", "Pattern", "Manufacturer", "Datasheet"};
inline constexpr std::array pcb_marking_sides{"Silk", "Assy"};
inline constexpr bool pcb_default_rotate_markings = false;

inline constexpr std::int64_t pcb_manufacturer_marking = 4;
inline constexpr std::int64_t pcb_footprint_name_marking = 7;
inline constexpr std::int64_t pcb_first_user_marking = 20;

// Settings can follow the board axes, but saved caption drawings always use
// the footprint's axes. The angle relates the two frames.
inline double pcb_marking_axes_angle(bool rotate_with_footprint, double placement_angle) {
    return rotate_with_footprint ? 0. : placement_angle;
}

inline CaptionAnchor pcb_local_caption(CaptionAnchor anchor, double axes_angle) {
    if (axes_angle != 0.) {
        anchor.position = geometry::transform(anchor.position, {}, -axes_angle);
        anchor.angle -= axes_angle;
    }
    return anchor;
}

inline std::optional<CaptionAnchor> pcb_fixed_caption_anchor(std::int64_t edge, geometry::Point size,
        geometry::Point center, bool mirrored) {
    constexpr auto quarter_turn = std::numbers::pi / 2.;
    if (mirrored && (edge == 4 || edge == 5)) edge = 9 - edge;
    switch (edge) {
    case 1: return CaptionAnchor{center, 0, 0, size.y > size.x ? quarter_turn : 0.};
    case 2: return CaptionAnchor{{center.x, center.y - size.y/2.}, 0, 1, 0.};
    case 3: return CaptionAnchor{{center.x, center.y + size.y/2.}, 0, -1, 0.};
    case 4: return CaptionAnchor{{center.x - size.x/2., center.y}, 0, 1, quarter_turn};
    case 5: return CaptionAnchor{{center.x + size.x/2., center.y}, 0, 1, -quarter_turn};
    case 6: return CaptionAnchor{{center.x + (mirrored ? -size.x/2. : size.x/2.), center.y - size.y/2.},
                                 mirrored ? 1 : -1, 1, 0.};
    default: return {};
    }
}

template<class Row, class Integer>
auto pcb_unique_refdes_drawings(std::span<const Row> drawings, Integer integer) {
    std::array<std::optional<std::size_t>, pcb_marking_sides.size()> selected;
    std::array<bool, pcb_marking_sides.size()> duplicate{};
    for (std::size_t index = 0; index < drawings.size(); ++index) {
        const auto& row = drawings[index];
        if (integer(row, "Type") != 7 || integer(row, "TextShow") != 2) continue;
        const auto side = integer(row, "Layer");
        if (side < 0 || static_cast<std::size_t>(side) >= selected.size()) continue;
        const auto layer = static_cast<std::size_t>(side);
        duplicate[layer] |= selected[layer].has_value();
        selected[layer] = index;
    }
    for (std::size_t side = 0; side < selected.size(); ++side)
        if (duplicate[side]) selected[side].reset();
    return selected;
}

struct PcbMarkingProperty {
    std::string_view name{};
    bool footprint = false;
};

inline constexpr PcbMarkingProperty pcb_bound_marking_property(std::int64_t mode) {
    constexpr std::array<PcbMarkingProperty, 8> properties{{
        {}, {"Name"}, {"RefDes"}, {"Value"}, {"Manufacturer"}, {"Name_Unique", true}, {"Datasheet"}, {"Name", true},
    }};
    return mode > 0 && mode < static_cast<std::int64_t>(properties.size()) ? properties[mode] : PcbMarkingProperty{};
}

inline constexpr std::int64_t legacy_global_marking_edge(std::int64_t alignment) {
    return alignment >= 0 && alignment <= 6 ? alignment + 1 : alignment;
}

inline std::string pcb_marking_prefix(std::string_view label, std::string_view separator, std::string_view side) {
    auto result = std::string(label);
    result.append(separator).append(side);
    return result;
}

inline std::u16string pcb_marking_field_key(std::u16string name) {
    std::erase(name, u' ');
    return lowercase_text(name);
}

} // namespace diptrace::detail
