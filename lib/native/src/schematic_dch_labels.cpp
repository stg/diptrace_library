#include "schematic_dch_input.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
constexpr std::size_t name_label = 0, refdes_label = 1;
constexpr std::array<std::string_view, 5> label_fields{
    "ShowName", "ShowRefDes", "ShowValue", "ShowManufacturer", "ShowDatasheet"};
constexpr std::array<std::string_view, 5> label_text{
    "Name", "RefDes", "Value", "Manufacturer", "Datasheet"};

std::optional<std::size_t> label_index(std::int64_t category, std::int64_t user, std::size_t user_count) {
    switch (category) {
    case 1: case 4: return name_label;
    case 2: return refdes_label;
    case 3: return 2;
    case 5:
        if (user >= 0 && static_cast<std::uint64_t>(user) < user_count)
            return label_fields.size() + static_cast<std::size_t>(user);
        return {};
    case 6: return 3;
    case 7: return 4;
    default: return {};
    }
}

struct Placement {
    std::int64_t state = 0, variant = 0, position = 0, horizontal = 0, vertical = 0;
    geometry::Point anchor{0., 0.};
    double angle = 0.;

    void place_at_edge(std::int64_t edge, geometry::Point shift, geometry::Point size) {
        if (const auto placement = legacy_caption_anchor(edge, shift, size)) {
            anchor = placement->position;
            horizontal = placement->horizontal;
            vertical = placement->vertical;
            angle = placement->angle;
        }
    }

    Tuple values(bool named) const {
        Tuple result{state};
        if (named) result.emplace_back(variant);
        result.insert(result.end(), {position, horizontal, vertical, anchor.x, anchor.y, angle});
        return result;
    }
};

std::int64_t other_edge(std::int64_t edge) {
    return opposite_caption_edge(edge, 7);
}

bool text_exceeds_body(LibraryImport& rows, Node part, geometry::Point size, const text::Layout& layout) {
    bool exceeds = false;
    const geometry::Point edge{size.x / 2.1, size.y / 2.1};
    constexpr std::string_view type = "SymbolDrawing";
    for (const auto shape : rows.children(*rows.child(part, "Shapes"), "Shape")) {
        if (!rows.boolean(type, shape, "Enabled") || rows.integer(type, shape, "Type") != 10) continue;
        const auto points = rows.children(*rows.child(shape, "Points_New"), "pt");
        if (points.empty()) throw std::invalid_argument("schematic symbol text requires an anchor point");
        // A legacy symbol drawing contains one text line after modernization.
        const auto lines = rows.children(*rows.child(shape, "TextLine"), "pt");
        const auto line = lines.empty() ? std::u16string{} : std::get<std::u16string>(rows.get("TextLine", lines.front(), "Text"));
        const std::array<std::u16string_view, 1> text_lines{line};
        const auto family = std::get<std::u16string>(rows.get(type, shape, "FontName"));
        const text::Drawing drawing{{rows.number("Point", points.front(), "X"), rows.number("Point", points.front(), "Y")},
            lines.empty() ? std::span<const std::u16string_view>{} : std::span<const std::u16string_view>{text_lines},
            {rows.number(type, shape, "FontSize"), rows.number(type, shape, "FontWidth"), rows.number(type, shape, "FontScale"),
             false, rows.boolean(type, shape, "VectorFont"), family}, rows.number(type, shape, "TextAngle"),
            rows.number(type, shape, "LineSpacing"), -1, -1};
        const auto box = layout.bounds(drawing, text::DrawingKind::symbol);
        exceeds |= box.left < -edge.x || box.right > edge.x || box.top < -edge.y || box.bottom > edge.y;
    }
    return exceeds;
}

void global_labels(LibraryImport& rows, Node schematic, const std::array<DchLabelSlot, 2>& saved) {
    std::array<Tuple, label_fields.size()> labels;
    for (std::size_t i = 0; i != labels.size(); ++i)
        labels[i] = i <= refdes_label ? Tuple{std::int64_t{2}, std::int64_t{1}, std::int64_t{7}}
                                    : Tuple{std::int64_t{2}, std::int64_t{7}};
    const auto fields = rows.append("GlobalUserFields", schematic, "ShowUserfield_Global");
    for (const auto& slot : saved) {
        if (const auto target = label_index(slot.mode, -1, 0)) {
            auto& values = labels[*target];
            values[0] = std::int64_t{1};
            values.back() = std::int64_t{slot.alignment};
            if (slot.mode == 4) values[1] = std::int64_t{2};
        } else if (slot.mode == 5)
            (void)rows.append("GlobalUserField", fields, "pt", {{"Name", slot.user_field},
                {"Value", user_field_label_key(slot.user_field)}, {"Show", std::int64_t{1}}, {"Align", std::int64_t{slot.alignment}}});
    }
    for (std::size_t i = 0; i != labels.size(); ++i)
        rows.update("Schematic", schematic, {{std::string(label_fields[i]) + "_Global", std::move(labels[i])}});
}

void instance_labels(LibraryImport& rows, const DchPlacedSymbol& symbol, const std::array<DchLabelSlot, 2>& global,
        std::span<const Node> users, bool older_numbering, const text::Layout& layout, const text::Style& style) {
    if (!symbol.legacy_labels) throw std::logic_error("legacy symbol is missing its label inputs");
    const auto part = symbol.part;
    const geometry::Point size{rows.number("Part", part, "Width"), rows.number("Part", part, "Height")};
    const auto outside = text_exceeds_body(rows, part, size, layout);
    std::vector<Placement> labels(label_fields.size() + users.size());
    struct Choice { std::optional<std::size_t> label; std::int64_t edge = 0, priority = 0; };
    std::array<Choice, 2> choices;
    const auto& saved = *symbol.legacy_labels;
    constexpr std::array<std::int64_t, 8> explicit_category{0, 0, 1, 2, 3, 4, 6, 7};
    for (std::size_t i = 0; i != choices.size(); ++i) {
        const auto& slot = saved[i];
        std::int64_t mode = slot.mode, category = global[i].mode, user = slot.user_field;
        if (older_numbering && mode > 5) mode += 2;
        if (mode > 0) {
            if (const auto inherited = label_index(category, user, users.size()); inherited && labels[*inherited].state == 0)
                labels[*inherited].state = 2;
            category = mode >= 8 ? 5 : explicit_category[static_cast<std::size_t>(mode)];
            if (mode >= 8) user = mode - 8;
        }
        const auto selected = label_index(category, user, users.size());
        if (selected && mode > 0) {
            labels[*selected].state = 1;
            if (*selected == name_label) labels[*selected].variant = mode == 5 ? 2 : mode == 2 ? 1 : 0;
        }
        choices[i] = {selected, selected && slot.alignment > 0 ? slot.alignment : global[i].alignment,
            category == 1 ? 2 : category == 2 ? 1 : category};
    }

    std::optional<std::array<bool, 4>> occupied;
    const auto automatic_edge = [&](std::size_t label) -> std::int64_t {
        if (!occupied) {
            occupied.emplace();
            for (const auto pin : rows.children(*rows.child(part, "Pins"), "Pin")) {
                if (!rows.boolean("Pin", pin, "Enabled")) continue;
                const auto turn = rows.integer("Pin", pin, "Orientation");
                (*occupied)[turn >= 0 && turn < 4 ? static_cast<std::size_t>(turn) : 0] = true;
            }
        }
        std::size_t preferred = 0;
        if (size.y > size.x) {
            const auto line = label < label_text.size() ? rows.get("Part", part, label_text[label])
                : rows.get("ComponentUserField", users[label - label_text.size()], "Value");
            if (layout.marking(std::get<std::u16string>(line), style).width > size.x) preferred = 1;
        }
        constexpr std::array<std::int64_t, 4> edges{2, 4, 5, 3};
        constexpr std::array<std::size_t, 4> pin_turns{1, 0, 2, 3};
        if (!(*occupied)[pin_turns[preferred]]) return edges[preferred];
        for (std::size_t i = 0; i != edges.size(); ++i)
            if (!(*occupied)[pin_turns[i]]) return edges[i];
        return 6;
    };

    std::int64_t first_edge = 2;
    for (std::size_t i = 0; i != choices.size(); ++i) {
        auto& choice = choices[i];
        if (choice.label) {
            const auto& slot = saved[i];
            auto& label = labels[*choice.label];
            if (slot.alignment > 0) label.position = choice.edge;
            if (outside || std::abs(slot.x) > .01 || std::abs(slot.y) > .01) {
                label.position = 8;
                if (choice.edge == 7) choice.edge = i == 0 ? automatic_edge(*choice.label) : other_edge(first_edge);
                // If both choices name the same label, an unrecognized second
                // edge leaves the first choice's anchor and alignment intact.
                if (choice.edge > 0 && choice.edge < 7) label.place_at_edge(choice.edge, {slot.x, slot.y}, size);
            }
        }
        if (i == 0)
            first_edge = choice.edge != 7 ? choice.edge : choice.label ? automatic_edge(*choice.label) : 2;
    }
    auto& first = choices[0];
    auto& second = choices[1];
    if ((first.edge == 7 && second.edge != 7) || std::ranges::any_of(choices, [&](const Choice& item) {
            return item.label && labels[*item.label].position == 8;
        })) second.priority = -1;
    if (first.priority > second.priority) {
        if (first.edge == 7 && first.label) first.edge = labels[*first.label].position = automatic_edge(*first.label);
        if (second.edge == 7 && second.label && first.edge != 1 && first.edge > 0 && first.edge < 7)
            labels[*second.label].position = other_edge(first.edge);
    }

    for (std::size_t i = 0; i != label_fields.size(); ++i)
        rows.update("Part", part, {{std::string(label_fields[i]), labels[i].values(i <= refdes_label)}});
    for (std::size_t i = 0; i != users.size(); ++i) {
        const auto& label = labels[label_fields.size() + i];
        rows.update("ComponentUserField", users[i], {{"Show", label.state}, {"Align", label.position},
            {"Horz", label.horizontal}, {"Vert", label.vertical}, {"X", label.anchor.x}, {"Y", label.anchor.y}, {"Angle", label.angle}});
    }
}
} // namespace

void DchInput::modernize_labels(const DchPreamble& head, Node settings, std::span<const DchPlacedSymbol> symbols,
        const DchLabelContext& context) {
    static const text::Layout default_layout;
    const auto& layout = context.text_layout ? *context.text_layout : default_layout;
    const auto& saved = head.legacy_labels;
    text::Style style;
    if (saved) {
        global_labels(rows_, head.schematic, *saved);
        style = {rows_.number("Settings", settings, "PartFontSize"), rows_.number("Schematic", head.schematic, "PartFontWidth"),
            rows_.number("Schematic", head.schematic, "PartFontScale"), false,
            rows_.boolean("Schematic", head.schematic, "PartFontVector"), context.font_name};
        if (!style.vector && !context.font_name.empty())
            rows_.update("Settings", settings, {{"MarkingFontName", std::u16string(context.font_name)}});
    }
    if (saved) for (const auto& symbol : symbols)
        instance_labels(rows_, symbol, *saved, rows_.children(*rows_.child(symbol.part, "UserFields"), "UserField"),
            version_ < 33, layout, style);
}

void normalize_placed_user_field_names(LibraryImport& rows, LibraryImport::Node part) {
    if (!rows.boolean("Part", part, "Enabled")) return;
    for (const auto user : rows.children(*rows.child(part, "UserFields"), "UserField")) {
        const auto name = std::get<std::u16string>(rows.get("ComponentUserField", user, "Name"));
        if (name.find_first_not_of(u' ') == std::u16string::npos)
            rows.update("ComponentUserField", user, {{"Name", u"Untitled"}});
    }
}

void DchInput::modernize_user_fields(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols) {
    for (const auto& symbol : symbols) normalize_placed_user_field_names(rows_, symbol.part);
    if (!head.legacy_labels) return;

    // Older DCH stores the two selected label choices, but has no global
    // user-field table. Complete it from the enabled placed components.
    const auto registry = rows_.child(head.schematic, "ShowUserfield_Global").value();
    std::unordered_set<std::u16string> keys;
    for (const auto row : rows_.children(registry, "pt"))
        keys.insert(std::get<std::u16string>(rows_.get("GlobalUserField", row, "Value")));
    for (const auto& symbol : symbols) {
        if (!rows_.boolean("Part", symbol.part, "Enabled")) continue;
        const auto fields = rows_.child(symbol.part, "UserFields").value();
        for (const auto row : rows_.children(fields, "UserField")) {
            auto name = std::get<std::u16string>(rows_.get("ComponentUserField", row, "Name"));
            auto key = user_field_label_key(name);
            if (keys.insert(key).second)
                (void)rows_.append("GlobalUserField", registry, "pt", {{"Name", std::move(name)}, {"Value", std::move(key)},
                    {"Show", std::int64_t{2}}, {"Align", std::int64_t{7}}});
        }
    }
}

void DchInput::shift_label_anchors(Node part, geometry::Point center) {
    for (const auto name : label_fields) {
        auto label = std::get<Tuple>(rows_.get("Part", part, name));
        if (std::get<std::int64_t>(label[label.size() - 6]) != 8) continue;
        auto& x = label[label.size() - 3];
        auto& y = label[label.size() - 2];
        x = std::get<double>(x) - center.x;
        y = std::get<double>(y) - center.y;
        rows_.update("Part", part, {{std::string(name), std::move(label)}});
    }
    for (const auto field : rows_.children(*rows_.child(part, "UserFields"), "UserField")) {
        constexpr std::string_view type = "ComponentUserField";
        if (rows_.integer(type, field, "Align") != 8) continue;
        rows_.update(type, field, {{"X", rows_.number(type, field, "X") - center.x},
            {"Y", rows_.number(type, field, "Y") - center.y}});
    }
}

} // namespace diptrace::detail
