#include "pcb_dip_encoder.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"

#include <diptrace/detail/comparison_projection.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/query.hpp>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <unordered_map>

namespace diptrace::detail {
namespace {
struct Caption {
    std::int64_t mode, edge;
    std::u16string text;
    CaptionAnchor anchor;
    bool supplied;
};

using MarkingRegistry = std::unordered_map<std::u16string, Record>;

constexpr text::VectorProfile dip_caption_profile(int version) {
    // The fractional-size and monospaced font extension begins the current font profile.
    return version >= 61 ? text::VectorProfile::current : text::VectorProfile::earlier;
}

text::Style caption_style(const Record& board, text::Style defaults) {
    return {optional_number(board, "CompFontSize", defaults.size),
        optional_number(board, "PatternFontWidth", -1.), optional_number(board, "PatternFontScale", 1.),
        optional_boolean(board, "CompFontMono", false), optional_boolean(board, "PatternFontVector", defaults.vector), defaults.family};
}

text::Style placement_style(const Record& component, text::Style style) {
    if (optional_boolean(component, "CustomMarkingFont", false))
        style.size = optional_number(component, "MarkingFontSize", 5.);
    return style;
}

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
        {2, "RefDes"}, {1, "Name"}, {3, "Value"}, {pcb_manufacturer_marking, "Manufacturer"},
        {pcb_footprint_name_marking, "Pattern"}, {6, "Datasheet"}}};
    for (const auto& [mode, label] : named)
        consider(mode, component, pcb_marking_prefix(label, "_", side), board, pcb_marking_prefix(label, "_Global_", side),
            layer == 0 && mode == 2 ? 1 : 2, [&] {
                return mode == pcb_footprint_name_marking ? pattern.text("Name") : std::get<std::u16string>(component.get(label, u""));
            });
    for (const auto& field : pcb_children(component, "UserFields", "UserField")) {
        auto key = pcb_marking_field_key(field.text("Name"));
        if (key.empty()) key = u"untitled";
        const auto choice = global_fields.find(key);
        consider(pcb_first_user_marking + static_cast<std::int64_t>(field.ordinal()), field, side,
            choice == global_fields.end() ? Record{} : choice->second, side, 2, [&] { return field.text("Value"); });
    }
    std::ranges::stable_sort(result, {}, [](const Caption& candidate) { return candidate.edge == 7; });
    return result;
}

std::vector<CaptionAnchor> caption_anchors(std::span<const Caption> captions, geometry::Point size,
        geometry::Point center, bool mirrored, const text::Style& style, const text::Layout& layout,
        double axes_angle = 0.) {
    if (axes_angle != 0.) center = geometry::transform(center, {}, axes_angle);
    const bool can_measure = style.vector || layout.has_system_fonts();
    auto last_edge = std::int64_t{0};
    CaptionAnchor last_anchor{};
    std::vector<CaptionAnchor> anchors;
    anchors.reserve(captions.size());
    for (std::size_t index = 0; index < captions.size(); ++index) {
        const auto& caption = captions[index];
        auto edge = caption.edge;
        if (edge == 7 && index >= 2) {
            if (!can_measure) break;
            const auto height = layout.marking(caption.text, style).height;
            const auto x = size.x / 2. + height / 3.;
            anchors.push_back({{center.x + (mirrored ? -x : x), center.y - size.y/2. + height * 1.5 * static_cast<double>(index - 2)},
                               mirrored ? 1 : -1, -1, 0.});
            continue;
        }
        if (edge == 7 && index == 0) {
            if (size.y > size.x && !can_measure) break;
            edge = size.y > size.x && layout.marking(caption.text, style).width > size.x ? 4 : 2;
        } else if (edge == 7) {
            if (last_edge == 8) {
                // The explicit caption's directed angle selects the axis.
                // A half-turn uses the side edges even though its text is horizontal.
                edge = std::cos(last_anchor.angle) < .7 ? (last_anchor.position.x > center.x ? 4 : 5)
                    : (last_anchor.position.y > center.y ? 2 : 3);
            } else edge = opposite_caption_edge(last_edge, last_edge);
        }
        last_anchor = pcb_fixed_caption_anchor(edge, size, center, mirrored).value_or(caption.anchor);
        last_edge = mirrored && (edge == 4 || edge == 5) ? 9 - edge : edge;
        anchors.push_back(last_anchor);
    }
    if (axes_angle != 0.) for (auto& anchor : anchors) anchor = pcb_local_caption(anchor, axes_angle);
    return anchors;
}

geometry::Point point_position(const Record& point) { return {point.number("X"), point.number("Y")}; }

bool matches_saved_number(double value, double expected, bool ascii) {
    return value == expected || (std::abs(expected) < unique_four_decimal_limit
        && (value == round_four_decimals(expected) || (ascii && value == round_integral(expected * 1000.) / 1000.)));
}

bool matches_saved_position(geometry::Point saved, geometry::Point position, geometry::Point printed_center, bool ascii) {
    const auto matches = [ascii](double value, double expected, double center) {
        const auto printed = expected + center;
        return value == expected || (std::abs(printed) < unique_four_decimal_limit
            && (value == round_four_decimals(printed) - center
                || (ascii && value == round_integral(printed * 1000.) / 1000. - center)));
    };
    return matches(saved.x, position.x, printed_center.x) && matches(saved.y, position.y, printed_center.y);
}

constexpr unsigned earlier_profile = 1, current_profile = 2;

Record saved_generated_caption(std::span<const Record> drawings, const Caption& caption, std::int64_t layer,
        const text::Style& style) {
    const auto is_role = [&](const Record& drawing) {
        return drawing.integer("Type") == 7 && drawing.integer("Layer") == layer && drawing.integer("TextShow") == caption.mode;
    };
    const auto found = std::ranges::find_if(drawings, is_role);
    if (found == drawings.end() || std::ranges::any_of(std::ranges::subrange(found + 1, drawings.end()), is_role)
            || !optional_boolean(*found, "MarkingGenerated", false)) return {};
    if (optional_boolean(*found, "VectorFont", true) != style.vector
            || optional_boolean(*found, "FontMono", false) != style.monospaced
            || !matches_saved_number(found->number("FontSize"), style.size, true)
            || !matches_saved_number(found->number("FontWidth"), style.width, true)
            || !matches_saved_number(found->number("FontScale"), style.scale, true)) return {};
    const auto points = pcb_children(*found, "Points_New", "pt");
    const auto lines = pcb_children(*found, "TextLine", "pt");
    return points.size() == 1 && lines.size() == 1 && lines.front().text("Text") == caption.text ? *found : Record{};
}

bool saved_caption_direction(const Record& drawing, const CaptionAnchor& anchor) {
    return drawing.integer("TextHorz") == anchor.horizontal && drawing.integer("TextVert") == anchor.vertical
        && matches_saved_number(drawing.number("TextAngle"), anchor.angle, true);
}

unsigned saved_caption_profiles(std::span<const Record> drawings, std::span<const Caption> captions, std::int64_t layer,
        std::span<const CaptionAnchor> earlier, std::span<const CaptionAnchor> current, const text::Style& style,
        geometry::Point printed_center) {
    unsigned matched = 0;
    const auto count = std::min(earlier.size(), current.size());
    for (std::size_t index = 0; index < count; ++index) {
        if (earlier[index].position == current[index].position) continue;
        const auto drawing = saved_generated_caption(drawings, captions[index], layer, style);
        if (!drawing.valid()) continue;
        const auto saved = point_position(drawing.child("Points_New").child("pt"));
        const auto matches = [&](const CaptionAnchor& anchor) {
            return matches_saved_position(saved, anchor.position, printed_center, true)
                && saved_caption_direction(drawing, anchor);
        };
        const auto old_match = matches(earlier[index]);
        const auto new_match = matches(current[index]);
        if (old_match != new_match) matched |= old_match ? earlier_profile : current_profile;
    }
    return matched;
}

void project_saved_stack(PcbPlacementOutput& placed, std::span<const Caption> captions, std::int64_t layer,
        std::span<const CaptionAnchor> target, std::span<const CaptionAnchor> other, const ExportNotices& notices) {
    const auto drawings = pcb_children(placed.pattern, "Shapes", "Shape");
    const geometry::Point printed_center{-placed.shift.x, -placed.shift.y};
    for (std::size_t index = 2; index < std::min(target.size(), other.size()); ++index) {
        const auto& caption = captions[index];
        if (!caption.supplied || caption.edge != 7) continue;
        const auto drawing = saved_generated_caption(drawings, caption, layer, placed.caption_style);
        if (!drawing.valid() || !saved_caption_direction(drawing, target[index])) continue;
        const auto point = point_position(drawing.child("Points_New").child("pt"));
        const auto matches = [&](geometry::Point anchor) {
            return matches_saved_position(point, anchor, {}, true)
                || matches_saved_position(point, anchor, printed_center, true);
        };
        const auto position = target[index].position;
        const auto written_x = position.x + printed_center.x;
        const auto written_y = position.y + printed_center.y;
        const auto fits = [](double value) { return std::abs(value) <= binary_number_limit; };
        if (!fits(written_x) || !fits(written_y)) continue;
        if (round_four_decimals(point.x + printed_center.x) == round_four_decimals(written_x)
                && round_four_decimals(point.y + printed_center.y) == round_four_decimals(written_y)) continue;
        // A three-place ASC anchor can prove the same layout without carrying
        // the additional precision saved in DIP.
        if (!matches(position) && !(saved_caption_direction(drawing, other[index]) && matches(other[index].position))) continue;
        placed.marking_positions.emplace_back(drawing.ordinal(), position);
        notices.add("pcb-marking-vector-profile", "Updated a generated marking position for the destination's vector font profile.",
            drawing, "The point is calculated from the component marking settings and footprint.", Severity::info);
    }
}

geometry::Point marking_dimensions(const PcbPlacementOutput& placed, bool binary) {
    if (!placed.marking_axes_angle) return placed.dimensions;
    // Measure the physical objects in board axes. A rotated envelope of
    // their combined local bounds can include empty corners.
    const PhysicalProjection projection{.offset = placed.shift,
        .number = binary ? +[](double value) { return wire::number_ticks(value) / 10'000.; } : nullptr,
        .marking_axes_angle = placed.marking_axes_angle};
    std::optional<geometry::Bounds> marking_body;
    const auto measure = [&](const Record& row) {
        if (const auto bounds = footprint_object_bounds(row, projection))
            marking_body = marking_body ? marking_body->united(*bounds) : bounds;
    };
    for (const auto& pad : pcb_children(placed.pattern, "Pads", "Pad"))
        if ((placed.marking_include_fiducials || pad.integer("PadShape_New") != 20)
                && !std::holds_alternative<Null>(pad.get("PadWidth_New"))
                && !std::holds_alternative<Null>(pad.get("PadHeight_New"))) measure(pad);
    for (const auto& drawing : pcb_children(placed.pattern, "Shapes", "Shape")) measure(drawing);
    for (const auto& hole : pcb_children(placed.pattern, "Holes", "Hole")) measure(hole);
    if (!marking_body) return placed.dimensions;
    return {marking_body->width() > 0. ? marking_body->width() : placed.dimensions.x,
            marking_body->height() > 0. ? marking_body->height() : placed.dimensions.y};
}

bool append_layer(PcbPlacementOutput& placed, std::vector<Caption> captions, std::int64_t layer,
        std::optional<geometry::Point>& dimensions,
        const text::Layout& layout, const std::optional<text::Layout>& alternate, const ExportNotices& notices) {
    const bool complete = std::ranges::all_of(captions, &Caption::supplied);
    const bool check_stack = alternate && placed.caption_style.vector && !placed.caption_style.monospaced
        && captions.size() > 2 && std::ranges::any_of(std::span(captions).subspan(2), [](const auto& caption) {
            return caption.supplied && caption.edge == 7;
        });
    if (complete && !check_stack) return true;
    if (!dimensions) dimensions = marking_dimensions(placed, alternate.has_value());
    const auto anchors = [&](const text::Layout& selected) {
        return caption_anchors(captions, *dimensions, placed.body_center,
            optional_boolean(placed.component, "BottomSide", false), placed.caption_style, selected, placed.marking_axes_angle.value_or(0.));
    };
    const auto positions = anchors(layout);
    if (positions.size() != captions.size()) return complete;
    if (check_stack) project_saved_stack(placed, captions, layer, positions, anchors(*alternate), notices);
    for (std::size_t index = 0; index < captions.size(); ++index) {
        auto& caption = captions[index];
        if (!caption.supplied) placed.captions.push_back({std::move(caption.text), positions[index], layer, caption.mode});
    }
    return true;
}
} // namespace

void rebuild_pcb_automatic_refdes(const Document& document, std::span<const PcbAutomaticRefdes> targets,
        const Diagnostics& diagnostics, std::optional<int> dip_version, const text::Layout* configured_layout) {
    if (targets.empty()) return;
    static const text::Layout builtin_layout;
    const auto& layout = configured_layout ? *configured_layout : builtin_layout;
    const auto older = layout.with_default_vector(dip_version ? dip_caption_profile(*dip_version) : text::VectorProfile::earlier);
    const auto newer = layout.with_default_vector(text::VectorProfile::current);
    const auto board = document.root().child("Board");
    const auto components = board.child("Components");
    const auto family = std::get<std::u16string>(board.get("CompFontName", u""));
    const auto shared = caption_style(board, {.family = family});
    MarkingRegistry globals;
    for (const auto& field : pcb_children(board, "Userfields_Global", "UserField")) globals.try_emplace(field.text("Value"), field);

    struct Pending {
        Record drawing, point;
        geometry::Point first, second, printed_center;
        unsigned profiles;
    };
    std::vector<Pending> pending;
    unsigned document_profiles = 0;
    for (const auto& target : targets) {
        const auto component = components.child("Component", target.component);
        const auto pattern = component.child("Pattern");
        const auto drawings = pattern.child("Shapes").children("Shape");
        const auto size = target.dimensions;
        const auto style = placement_style(component, shared);
        const auto mirrored = optional_boolean(component, "BottomSide", false);
        for (std::size_t side = 0; side < target.drawings.size(); ++side) {
            if (!target.drawings[side]) continue;
            const auto captions = pending_captions(component, pattern, board, globals, static_cast<std::int64_t>(side));
            const auto selected = std::ranges::find_if(captions, [](const Caption& value) {
                return value.mode == 2 && value.edge == 7;
            });
            if (selected == captions.end()) continue;
            const auto index = static_cast<std::size_t>(selected - captions.begin());
            const auto first = caption_anchors(captions, size, target.center, mirrored, style, older, target.axes_angle);
            if (index >= first.size()) continue;
            const auto drawing = drawings.at(*target.drawings[side]);
            const auto point = drawing.child("Points_New").child("pt");
            const auto saved = point_position(point);
            // The built-in profiles differ in proportional vector stack height.
            const auto needs_profile = !dip_version && style.vector && !style.monospaced
                && first.size() > 2 && captions.back().edge == 7;
            if (!needs_profile) {
                if (!matches_saved_position(saved, first[index].position, target.printed_center, !dip_version))
                    pending.push_back({drawing, point, first[index].position, first[index].position, target.printed_center, 0});
                continue;
            }
            const auto second = caption_anchors(captions, size, target.center, mirrored, style, newer, target.axes_angle);
            if (index >= second.size()) continue;
            const auto profiles = saved_caption_profiles(drawings, captions, static_cast<std::int64_t>(side), first, second,
                                                         style, target.printed_center);
            document_profiles |= profiles;
            if (!matches_saved_position(saved, first[index].position, target.printed_center, true)
                    && !matches_saved_position(saved, second[index].position, target.printed_center, true))
                pending.push_back({drawing, point, first[index].position, second[index].position, target.printed_center, profiles});
        }
    }

    std::vector<std::string> repaired, ambiguous;
    for (auto& repair : pending) {
        const auto profiles = repair.profiles ? repair.profiles : document_profiles;
        if (repair.first != repair.second && profiles != earlier_profile && profiles != current_profile) {
            if (diagnostics.report) ambiguous.push_back(repair.drawing.path());
            continue;
        }
        const auto position = profiles == current_profile ? repair.second : repair.first;
        repair.point.update({{"X", round_four_decimals(position.x + repair.printed_center.x) - repair.printed_center.x},
                             {"Y", round_four_decimals(position.y + repair.printed_center.y) - repair.printed_center.y}});
        if (diagnostics.report) repaired.push_back(repair.drawing.path());
    }
    const auto report = [&](std::string rule, std::string message, std::vector<std::string>& paths, std::string detail) {
        if (!paths.empty()) diagnostics.report->notices.push_back({std::move(rule), dip_version ? "dip" : "asc",
            std::move(message), std::move(paths), std::move(detail), Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    };
    if (diagnostics.report) {
        report("pcb-generated-refdes-auto-position", "Rebuilt automatic reference designation positions.", repaired,
               "The footprint, marking settings and drawing identity are retained.");
        report("pcb-generated-refdes-auto-profile", "The saved markings do not establish an ASC vector font profile.", ambiguous,
               "The saved marking positions are retained.");
    }
}

void plan_pcb_captions(std::span<PcbPlacementOutput> placements, const Record& board,
        text::Style defaults, const text::Layout* configured_layout, const ExportNotices& notices,
        std::optional<text::VectorProfile> dip_profile) {
    if (placements.empty()) return;
    static const text::Layout builtin_layout;
    using text::VectorProfile;
    const auto& base = configured_layout ? *configured_layout : builtin_layout;
    const auto layout = base.with_default_vector(dip_profile.value_or(VectorProfile::earlier));
    const auto alternate = dip_profile ? std::optional{base.with_default_vector(
        *dip_profile == VectorProfile::earlier ? VectorProfile::current : VectorProfile::earlier)} : std::nullopt;
    const auto shared = caption_style(board, defaults);
    MarkingRegistry globals;
    for (const auto& field : pcb_children(board, "Userfields_Global", "UserField")) globals.try_emplace(field.text("Value"), field);
    for (auto& placed : placements) {
        if (placed.hide_markings || !optional_boolean(placed.component, "Enabled", true)) continue;
        placed.caption_style = placement_style(placed.component, shared);
        std::optional<geometry::Point> dimensions;
        for (std::int64_t layer = 0; layer < static_cast<std::int64_t>(pcb_marking_sides.size()); ++layer)
            if (!append_layer(placed, pending_captions(placed.component, placed.pattern, board, globals, layer),
                    layer, dimensions, layout, alternate, notices))
                notices.add("calculated-marking-font-resources", "Kept marking settings awaiting system font measurements.", placed.component,
                    "The receiving editor can reconstruct the drawings. Supply a text layout provider for calculated geometry.", Severity::info);
        if (!placed.captions.empty()) notices.add("calculated-marking-geometry", "Constructed absent component marking drawings.",
            placed.component, "The authored model is unchanged.", Severity::info);
    }
}

void DipEncoder::plan_captions() {
    caption_family_ = std::get<std::u16string>(board_.get("CompFontName", u""));
    plan_pcb_captions(placements_, board_,
        {.size = options_.font_size, .vector = options_.vector_font, .family = caption_family_},
        options_.text_layout.get(), notices_, dip_caption_profile(version_));
}

namespace {
std::vector<PcbPlacementOutput> comparison_marking_placements(const Document& document,
        std::span<const std::string> paths, const text::Layout* layout, Format format, int dip_version, std::u16string_view family) {
    if (format != Format::dip && format != Format::asc)
        throw std::invalid_argument("expected DIP or PCB ASC marking output");
    const auto board = document.root().child("Board");
    const auto settings = board.child_count("Settings") ? board.child("Settings") : Record{};
    const auto show_fiducials = !settings.valid() || optional_boolean(settings, "ShowCompFiducials", true);
    const Diagnostics diagnostics;
    const ExportNotices notices(diagnostics, format == Format::asc ? "asc" : "dip");
    std::vector<PcbPlacementOutput> placements;
    placements.reserve(paths.size());
    for (const auto& path : paths) {
        const auto component = one(board, path);
        if (component.type() != "PcbComponent") throw std::invalid_argument("expected a placed PCB component");
        placements.push_back(pcb_placement_output(component, board, show_fiducials, notices, format));
    }
    const pcb::DipOutputContext defaults;
    const auto style = format == Format::asc ? text::Style{.family = family}
                                            : text::Style{.size = defaults.font_size, .vector = defaults.vector_font, .family = family};
    const auto profile = format == Format::dip ? std::optional{dip_caption_profile(dip_version)} : std::nullopt;
    plan_pcb_captions(placements, board, style, layout, notices, profile);
    return placements;
}
} // namespace

std::vector<GeneratedPcbMarking> ComparisonProjection::pcb_markings(const Document& document,
        std::span<const std::string> paths, const text::Layout* layout, Format format, int dip_version) {
    const auto family = std::get<std::u16string>(document.root().child("Board").get("CompFontName", u""));
    const auto placements = comparison_marking_placements(document, paths, layout, format, dip_version, family);
    std::vector<GeneratedPcbMarking> result;
    for (const auto& placed : placements) {
        const auto& style = placed.caption_style;
        for (const auto& caption : placed.captions)
            result.push_back({placed.component.path(), caption.layer, caption.mode, caption.text,
                std::u16string{style.family}, caption.anchor, placed.shift, style.size, style.width, style.scale,
                style.vector, style.monospaced});
    }
    return result;
}

std::vector<std::pair<std::string, geometry::Point>> ComparisonProjection::pcb_dip_marking_positions(
        const Document& document, std::span<const std::string> paths, const text::Layout* layout, int version) {
    const auto family = std::get<std::u16string>(document.root().child("Board").get("CompFontName", u""));
    const auto placements = comparison_marking_placements(document, paths, layout, Format::dip, version, family);
    std::vector<std::pair<std::string, geometry::Point>> result;
    for (const auto& placed : placements) {
        if (placed.marking_positions.empty()) continue;
        const auto drawings = placed.pattern.child("Shapes");
        for (const auto& [ordinal, position] : placed.marking_positions)
            result.emplace_back(drawings.child("Shape", ordinal).path(), geometry::Point{
                wire::number_ticks(position.x - placed.shift.x) / 10'000.,
                wire::number_ticks(position.y - placed.shift.y) / 10'000.});
    }
    return result;
}

} // namespace diptrace::detail
