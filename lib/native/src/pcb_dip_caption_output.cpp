#include "pcb_dip_encoder.hpp"
#include "pcb_markings.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace diptrace::detail {
namespace {
using geometry::Point;
constexpr auto quarter_turn = std::numbers::pi / 2.;

struct Caption {
    std::int64_t mode, edge;
    std::u16string text;
    CaptionAnchor anchor;
    bool supplied;
};

using MarkingRegistry = std::unordered_map<std::u16string, Record>;

std::vector<Caption> pending_captions(const Record& component, const Record& pattern, const Record& board,
                                     const MarkingRegistry& global_fields, std::int64_t layer) {
    const auto side = pcb_marking_sides[static_cast<std::size_t>(layer)];
    std::unordered_map<std::int64_t, bool> supplied;
    for (const auto& shape : pcb_children(pattern, "Shapes", "Shape"))
        if (shape.integer("Type") == 7 && shape.integer("Layer") == layer)
            supplied.insert_or_assign(shape.integer("TextShow"), optional_boolean(shape, "MarkingGenerated", false));
    std::vector<Caption> result;
    const auto consider = [&](std::int64_t mode, const Record& owner, const std::string& prefix, const Record& defaults,
                              const std::string& global, std::int64_t show_default, auto value) {
        const auto existing = supplied.find(mode);
        if (existing != supplied.end() && !existing->second) return;
        auto show = optional_integer(owner, prefix + "Show", 0);
        if (!show) show = defaults.valid() ? optional_integer(defaults, global + "Show", show_default) : show_default;
        if (show == 2) return;
        auto edge = optional_integer(owner, prefix + "Align", 0);
        if (!edge) edge = defaults.valid() ? optional_integer(defaults, global + "Align", 7) : 7;
        result.push_back({mode, edge, value(),
            {{optional_number(owner, prefix + "X", 0.), optional_number(owner, prefix + "Y", 0.)},
             static_cast<int>(optional_integer(owner, prefix + "Horz", 0)),
             static_cast<int>(optional_integer(owner, prefix + "Vert", 0)), optional_number(owner, prefix + "Angle", 0.)},
            existing != supplied.end()});
    };
    // Explicit placements precede automatic ones. The relative order of other
    // labels determines the choice of edges when several share a footprint.
    constexpr std::array<std::pair<std::int64_t, std::string_view>, 6> named{{
        {2, "RefDes"}, {1, "Name"}, {3, "Value"}, {7, "Manufacturer"}, {4, "Pattern"}, {6, "Datasheet"}}};
    for (const auto& [mode, label] : named)
        consider(mode, component, pcb_marking_prefix(label, "_", side), board, pcb_marking_prefix(label, "_Global_", side),
            layer == 0 && mode == 2 ? 1 : 2, [&] {
                return mode == 4 ? pattern.text("Name") : std::get<std::u16string>(component.get(label, u""));
            });
    for (const auto& field : pcb_children(component, "UserFields", "UserField")) {
        auto key = pcb_marking_field_key(field.text("Name"));
        if (key.empty()) key = u"untitled";
        const auto choice = global_fields.find(key);
        consider(20 + static_cast<std::int64_t>(field.ordinal()), field, side,
            choice == global_fields.end() ? Record{} : choice->second, side, 2, [&] { return field.text("Value"); });
    }
    std::ranges::stable_sort(result, {}, [](const Caption& candidate) { return candidate.edge == 7; });
    return result;
}

CaptionAnchor placement_at(std::int64_t edge, Point size, Point center, bool mirrored, const CaptionAnchor& current) {
    if (mirrored && (edge == 4 || edge == 5)) edge = 9 - edge;
    switch (edge) {
    case 1: return {center, 0, 0, size.y > size.x ? quarter_turn : 0.};
    case 2: return {{center.x, center.y - size.y/2.}, 0, 1, 0.};
    case 3: return {{center.x, center.y + size.y/2.}, 0, -1, 0.};
    case 4: return {{center.x - size.x/2., center.y}, 0, 1, quarter_turn};
    case 5: return {{center.x + size.x/2., center.y}, 0, 1, -quarter_turn};
    case 6: return {{center.x + (mirrored ? -size.x/2. : size.x/2.), center.y - size.y/2.}, mirrored ? 1 : -1, 1, 0.};
    default: return current;
    }
}

bool append_layer(PcbPlacementOutput& placed, std::vector<Caption> captions, std::int64_t layer, const text::Layout& layout) {
    if (std::ranges::all_of(captions, &Caption::supplied)) return true;
    const auto size = placed.dimensions, center = placed.body_center;
    const bool mirrored = optional_boolean(placed.component, "BottomSide", false);
    const auto& style = placed.caption_style;
    const bool can_measure = style.vector || layout.has_system_fonts();
    auto last_edge = std::int64_t{0};
    CaptionAnchor last_anchor{};
    std::vector<PcbCaptionDrawing> added;
    for (std::size_t index = 0; index < captions.size(); ++index) {
        auto& caption = captions[index];
        auto edge = caption.edge;
        if (edge == 7 && index >= 2) {
            if (!can_measure) return false;
            const auto height = layout.marking(caption.text, style).height;
            const auto x = size.x / 2. + height / 3.;
            if (!caption.supplied) added.push_back({std::move(caption.text),
                {{center.x + (mirrored ? -x : x), center.y - size.y/2. + height * 1.5 * static_cast<double>(index - 2)},
                 mirrored ? 1 : -1, -1, 0.}, layer, caption.mode});
            continue;
        }
        if (edge == 7 && index == 0) {
            if (size.y > size.x && !can_measure) return false;
            edge = size.y > size.x && layout.marking(caption.text, style).width > size.x ? 4 : 2;
        } else if (edge == 7) {
            if (last_edge == 8)
                edge = std::abs(std::cos(last_anchor.angle)) < .7 ? (last_anchor.position.x > center.x ? 4 : 5)
                    : (last_anchor.position.y > center.y ? 2 : 3);
            else edge = opposite_caption_edge(last_edge, last_edge);
        }
        last_anchor = placement_at(edge, size, center, mirrored, caption.anchor);
        last_edge = mirrored && (edge == 4 || edge == 5) ? 9 - edge : edge;
        if (!caption.supplied) added.push_back({std::move(caption.text), last_anchor, layer, caption.mode});
    }
    for (auto& caption : added) placed.captions.push_back(std::move(caption));
    return true;
}
} // namespace

void DipEncoder::plan_captions() {
    if (placements_.empty()) return;
    static const text::Layout builtin_layout;
    const auto& layout = options_.text_layout ? *options_.text_layout : builtin_layout;
    caption_family_ = std::get<std::u16string>(board_.get("CompFontName", u""));
    const text::Style shared{optional_number(board_, "CompFontSize", options_.font_size),
        optional_number(board_, "PatternFontWidth", -1.), optional_number(board_, "PatternFontScale", 1.),
        optional_boolean(board_, "CompFontMono", false), optional_boolean(board_, "PatternFontVector", options_.vector_font), caption_family_};
    MarkingRegistry globals;
    for (const auto& field : pcb_children(board_, "Userfields_Global", "UserField")) globals.try_emplace(field.text("Value"), field);
    for (auto& placed : placements_) {
        if (placed.hide_markings || !optional_boolean(placed.component, "Enabled", true)) continue;
        placed.caption_style = shared;
        if (optional_boolean(placed.component, "CustomMarkingFont", false))
            placed.caption_style.size = optional_number(placed.component, "MarkingFontSize", 5.);
        for (std::int64_t layer = 0; layer < static_cast<std::int64_t>(pcb_marking_sides.size()); ++layer)
            if (!append_layer(placed, pending_captions(placed.component, placed.pattern, board_, globals, layer), layer, layout))
                notices_.add("calculated-marking-font-resources", "Kept marking settings awaiting system font measurements.", placed.component,
                    "The receiving editor can reconstruct the drawings. Supply a text layout provider for calculated geometry.", Severity::info);
        if (!placed.captions.empty()) notices_.add("calculated-marking-geometry", "Constructed absent component marking drawings.",
            placed.component, "The authored model is unchanged.", Severity::info);
    }
}

} // namespace diptrace::detail
