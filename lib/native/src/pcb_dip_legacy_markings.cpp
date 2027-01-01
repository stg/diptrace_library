#include "pcb_dip_input.hpp"
#include "pcb_markings.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using geometry::Point;
constexpr auto quarter_turn = std::numbers::pi / 2.;

struct Marking {
    std::int64_t show = 0, alignment = 0;
    CaptionAnchor anchor{{}, 0, 0, 0.};
};

struct Choice {
    std::int64_t category, alignment, explicit_edge;
    Point shift;
    std::optional<std::size_t> marking;
};

std::optional<std::size_t> marking_index(std::int64_t category, std::int64_t field, std::size_t field_count) {
    switch (category) {
    case 1: return 1; // Name
    case 2: return 0; // RefDes
    case 3: return 2; // Value
    case 4: return 3; // Pattern
    case 5:
        if (field >= 0 && static_cast<std::size_t>(field) < field_count)
            return pcb_marking_labels.size() + static_cast<std::size_t>(field);
        return {};
    case 6: return 4; // Manufacturer
    case 7: return 5; // Datasheet
    default: return {};
    }
}

std::int64_t marking_priority(std::int64_t category) {
    return category == 1 ? 2 : category == 2 ? 1 : category;
}

std::u16string text_value(LibraryImport& rows, std::string_view type, Node node, std::string_view field) {
    auto value = rows.get(type, node, field);
    if (auto* text = std::get_if<std::u16string>(&value)) return std::move(*text);
    return {};
}

struct CaptionMetrics {
    const text::Layout& layout;
    bool estimated = false;

    text::Style available(text::Style style) {
        if (!style.vector && !layout.has_system_fonts()) {
            style.vector = true;
            estimated = true;
        }
        return style;
    }
};

bool text_outside(LibraryImport& rows, const DipPlacement& placed, Point box, CaptionMetrics& metrics) {
    constexpr std::string_view type = "PcbPatternDrawing";
    const auto x = box.x / 2.1, y = box.y / 2.1;
    for (const auto& slot : placed.drawings) {
        if (!slot.drawing || rows.integer(type, *slot.drawing, "Type") != 7) continue;
        const auto shape = *slot.drawing;
        const auto points = rows.children(*rows.child(shape, "Points_New"), "pt");
        if (points.empty()) continue;
        const auto lines = rows.children(*rows.child(shape, "TextLine"), "pt");
        const auto body = lines.empty() ? std::u16string{} : text_value(rows, "TextLine", lines.front(), "Text");
        const auto family = text_value(rows, type, shape, "FontName");
        const std::array<std::u16string_view, 1> text_lines{body};
        const auto style = metrics.available({rows.number(type, shape, "FontSize"), rows.number(type, shape, "FontWidth"),
            rows.number(type, shape, "FontScale"), false, rows.boolean(type, shape, "VectorFont"), family});
        const text::Drawing drawing{{rows.number("Point", points.front(), "X"), rows.number("Point", points.front(), "Y")},
            lines.empty() ? std::span<const std::u16string_view>{} : text_lines, style, rows.number(type, shape, "TextAngle"),
            rows.number(type, shape, "LineSpacing"), static_cast<int>(rows.integer(type, shape, "TextHorz")),
            static_cast<int>(rows.integer(type, shape, "TextVert"))};
        const auto bounds = metrics.layout.bounds(drawing, text::DrawingKind::footprint);
        if (bounds.left < -x || bounds.right > x || bounds.top < -y || bounds.bottom > y) return true;
    }
    return false;
}

void store_marking(LibraryImport& rows, Node node, std::string_view type, const std::string& prefix, const Marking& marking) {
    const auto& anchor = marking.anchor;
    rows.update(type, node, {{prefix + "Show", marking.show}, {prefix + "Align", marking.alignment},
        {prefix + "Horz", std::int64_t{anchor.horizontal}}, {prefix + "Vert", std::int64_t{anchor.vertical}},
        {prefix + "X", anchor.position.x}, {prefix + "Y", anchor.position.y}, {prefix + "Angle", anchor.angle}});
}

void apply_legacy_captions(LibraryImport& rows, const DipPlacement& placed, const DipPreamble& head, int revision,
                           const text::Style& board_style, CaptionMetrics& metrics) {
    const auto component = *placed.component, pattern = *placed.pattern;
    const auto& saved = *placed.legacy_markings;
    constexpr auto part_type = "PcbComponent", user_type = "PcbUserField";
    const auto users = rows.children(*rows.child(component, "UserFields"), "UserField");
    auto size = Point{rows.number("PcbPattern", pattern, "Width"), rows.number("PcbPattern", pattern, "Height")};
    const auto component_angle = rows.number(part_type, component, "Angle");
    const auto angle = component_angle + saved.extra_rotation_degrees * std::numbers::pi / 180.;
    const bool outside = text_outside(rows, placed, size, metrics);
    const bool bottom = rows.boolean(part_type, component, "BottomSide");
    if (std::llround(component_angle / quarter_turn) % 2 != 0) std::swap(size.x, size.y);

    std::vector<Marking> markings(pcb_marking_labels.size() + users.size());
    std::array<Choice, 2> choices;
    for (std::size_t slot = 0; slot < choices.size(); ++slot) {
        auto category = head.legacy_markings[2*slot];
        auto field = saved.user_fields[slot];
        auto mode = saved.choices[2*slot];
        auto alignment = legacy_global_marking_edge(head.legacy_markings[2*slot + 1]);
        if (revision < 39 && mode > 5) mode += 2;
        if (mode > 0) {
            if (const auto inherited = marking_index(category, field, users.size()); inherited && markings[*inherited].show == 0)
                markings[*inherited].show = 2;
            category = mode >= 8 ? 5 : mode < 6 ? mode - 1 : mode;
            if (mode >= 8) field = mode - 8;
        }
        const auto selected = marking_index(category, field, users.size());
        const auto explicit_edge = saved.choices[2*slot + 1];
        if (selected && mode > 0) markings[*selected].show = 1;
        if (selected && explicit_edge > 0) alignment = explicit_edge;
        choices[slot] = {category, alignment, explicit_edge, {saved.positions[2*slot], saved.positions[2*slot + 1]}, selected};
    }

    std::array<std::optional<std::int64_t>, 2> automatic_edges;
    const auto automatic = [&](std::size_t slot) -> std::int64_t {
        auto& edge = automatic_edges[slot];
        if (edge) return *edge;
        edge = 2;
        if (size.y > size.x && choices[slot].marking) {
            const auto selection = *choices[slot].marking;
            const auto value = selection == 3 ? text_value(rows, "PcbPattern", pattern, "Name")
                : selection < pcb_marking_labels.size() ? text_value(rows, part_type, component, pcb_marking_labels[selection])
                : text_value(rows, user_type, users[selection - pcb_marking_labels.size()], "Value");
            if (metrics.layout.marking(value, metrics.available(board_style), 1.).width > size.x) edge = 4;
        }
        return *edge;
    };
    std::int64_t first_edge = 2;
    for (std::size_t slot = 0; slot < choices.size(); ++slot) {
        auto& choice = choices[slot];
        // Both saved choices can apply to the same label. The second edge
        // follows the first choice's position upgrade in saved slot order.
        if (choice.marking && choice.explicit_edge > 0)
            markings[*choice.marking].alignment = choice.explicit_edge;
        if (choice.marking && (outside || std::abs(angle) > .001 || std::abs(choice.shift.x) > .01
                || std::abs(choice.shift.y) > .01 || (bottom && choice.alignment == 6))) {
            auto& marking = markings[*choice.marking];
            marking.alignment = 8;
            if (choice.alignment == 7) choice.alignment = slot == 0 ? automatic(slot) : opposite_caption_edge(first_edge, 7);
            if (auto anchor = legacy_caption_anchor(choice.alignment, choice.shift, size)) {
                anchor->position = geometry::transform(anchor->position, {}, -angle);
                anchor->angle -= angle;
                marking.anchor = *anchor;
            }
        }
        if (slot == 0) first_edge = choice.alignment == 7 ? automatic(slot) : choice.alignment;
    }

    auto& first = choices[0];
    const auto& second = choices[1];
    const bool first_has_priority = (first.alignment == 7 && second.alignment != 7)
        || std::ranges::any_of(choices, [&](const Choice& choice) { return choice.marking && markings[*choice.marking].alignment == 8; })
        || marking_priority(first.category) > marking_priority(second.category);
    if (first_has_priority) {
        if (first.alignment == 7 && first.marking) first.alignment = markings[*first.marking].alignment = automatic(0);
        if (second.alignment == 7 && second.marking && first.alignment != 1 && first.alignment >= 2 && first.alignment <= 6)
            markings[*second.marking].alignment = opposite_caption_edge(first.alignment, 7);
    }
    if (bottom) for (const auto& choice : choices) if (choice.marking && markings[*choice.marking].alignment != 8) {
        if (choice.alignment == 4) markings[*choice.marking].alignment = 5;
        if (choice.alignment == 5) markings[*choice.marking].alignment = 4;
    }

    rows.update(part_type, component, {
        {"CustomMarkingFont", rows.definition(part_type, "CustomMarkingFont").default_value.value()},
        {"MarkingFontSize", rows.definition(part_type, "MarkingFontSize").default_value.value()},
        {"MarkingFontAll", rows.definition(part_type, "MarkingFontAll").default_value.value()},
    });
    for (std::size_t index = 0; index < pcb_marking_labels.size(); ++index) {
        const auto label = pcb_marking_labels[index];
        store_marking(rows, component, part_type, pcb_marking_prefix(label, "_", "Silk"), markings[index]);
        store_marking(rows, component, part_type, pcb_marking_prefix(label, "_", "Assy"), {});
    }
    for (std::size_t index = 0; index < users.size(); ++index) {
        store_marking(rows, users[index], user_type, "Silk", markings[pcb_marking_labels.size() + index]);
        store_marking(rows, users[index], user_type, "Assy", {});
    }
}
} // namespace

void DipInput::modernize_legacy_markings(const DipPreamble& head, std::span<const DipPlacement> placements,
                                       const text::Layout& layout, const Diagnostics& diagnostics) {
    if (version_ >= 47) return;
    const auto family = text_value(rows_, "Board", head.board, "CompFontName");
    const text::Style style{rows_.number("Board", head.board, "CompFontSize"), -2., 1., false, false, family};
    CaptionMetrics metrics{layout};
    std::size_t count = 0;
    for (const auto& placed : placements) if (placed.component && placed.legacy_markings) {
        apply_legacy_captions(rows_, placed, head, version_, style, metrics);
        ++count;
    }
    if (!diagnostics.report || !count) return;
    diagnostics.report->notices.push_back({"legacy-marking-settings", "dip", "Modernized legacy component caption settings.", {},
        "Named captions and their anchors remain editable.", Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    if (metrics.estimated) diagnostics.report->notices.push_back({"legacy-marking-font-resources", "dip",
        "Estimated legacy caption layout using vector font measurements.", {},
        "Supply a system font provider to measure the original typeface.", Severity::warning, Operation::import_,
        diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
