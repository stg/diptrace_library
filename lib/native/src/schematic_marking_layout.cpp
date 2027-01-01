#include "schematic_marking_layout.hpp"
#include "schematic_angles.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_schema.hpp"

#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>

namespace diptrace::detail {
namespace {

struct Definition { std::string_view text, local, global; std::int64_t kind; };
constexpr std::array definitions{
    Definition{"RefDes", "ShowRefDes", "ShowRefDes_Global", 2},
    Definition{"Name", "ShowName", "ShowName_Global", 1},
    Definition{"Value", "ShowValue", "ShowValue_Global", 3},
    Definition{"Manufacturer", "ShowManufacturer", "ShowManufacturer_Global", 5},
    Definition{"Datasheet", "ShowDatasheet", "ShowDatasheet_Global", 6}
};
constexpr std::int64_t first_user_kind = 20;
constexpr std::int64_t automatic = 7, explicit_position = 8;
constexpr double right_angle = std::numbers::pi / 2.;

double number(const Value& value) {
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    return std::get<double>(value);
}

double projected(double (*quantize)(double), double value) {
    return quantize ? quantize(value) : value;
}

std::optional<std::u16string> common_family(const Record& design) {
    std::optional<std::u16string> family;
    for (const auto& part : schematic_children(design, "Components", "Part")) {
        if (!part.boolean("Enabled")) continue;
        for (const auto& shape : schematic_children(part, "Shapes", "Shape")) {
            if (!shape.boolean("Enabled") || !shape.boolean("MarkingGenerated")) continue;
            auto name = shape.text("FontName");
            if (family && *family != name) return {};
            if (!family) family = std::move(name);
        }
    }
    return family;
}

struct Anchor {
    geometry::Point point;
    double angle;
    std::int64_t horizontal, vertical;
};

struct SymbolEdges {
    double half_width, half_height;
    std::array<double, 4> pin_lengths{};
    std::array<bool, 4> occupied{};

    explicit SymbolEdges(const Record& part, double (*length)(double))
        : half_width(projected(length, part.number("Width")) / 2.),
          half_height(projected(length, part.number("Height")) / 2.) {
        for (const auto& pin : schematic_children(part, "Pins", "Pin")) {
            if (!pin.boolean("Enabled")) continue;
            const auto orientation = pin.integer("Orientation");
            const auto index = static_cast<std::size_t>(orientation >= 0 && orientation < 4 ? orientation : 0);
            occupied[index] = true;
            pin_lengths[index] = std::max(pin_lengths[index], projected(length, pin.number("Length")));
        }
    }

    std::int64_t free_edge(bool prefer_left) const {
        if (prefer_left && !occupied[0]) return 4;
        for (const auto& [pin, edge] : {std::pair{1, 2}, {0, 4}, {2, 5}, {3, 3}})
            if (!occupied[static_cast<std::size_t>(pin)]) return edge;
        return 6;
    }

    Anchor place(std::int64_t position) const {
        switch (position) {
        case 1: return {{0, 0}, half_height > half_width ? right_angle : 0., 0, 0};
        case 2: return {{0, -half_height - pin_lengths[1]}, 0, 0, 1};
        case 3: return {{0, half_height + pin_lengths[3]}, 0, 0, -1};
        case 4: return {{-half_width - pin_lengths[0], 0}, right_angle, 0, 1};
        case 5: return {{half_width + pin_lengths[2], 0}, right_angle, 0, -1};
        case 6: return {{half_width, -half_height}, 0, -1, 1};
        default: throw std::invalid_argument("unsupported schematic marking position");
        }
    }
};

std::int64_t second_edge(std::int64_t previous, const Anchor& anchor) {
    if (previous == explicit_position) {
        if (std::cos(anchor.angle) < .7) return anchor.point.x > 0 ? 4 : 5;
        return anchor.point.y > 0 ? 2 : 3;
    }
    constexpr std::array opposite{0, 3, 3, 2, 5, 4, 3};
    return opposite.at(static_cast<std::size_t>(previous));
}

bool vacant(const Record& shape, bool disabled) {
    if (!disabled && (shape.boolean("Enabled") || shape.integer("Type") != 0)) return false;
    if (shape.integer("Group") >= 0 || shape.child("Points_New").child_count("pt")) return false;
    for (const auto& line : shape.child("TextLine").children("pt")) if (!line.text("Text").empty()) return false;
    return shape.incoming().empty();
}

struct Request {
    std::int64_t kind, position;
    std::optional<std::size_t> slot;
    std::u16string text;
    Anchor explicit_anchor;
    bool show_part;
};

} // namespace

std::optional<std::u16string> schematic_marking_family(const Record& design) {
    const auto settings = design.child("Settings");
    if (settings.has("MarkingFontName")) return settings.text("MarkingFontName");
    auto family = common_family(design);
    if (family && family->empty() && design.boolean("PartFontVector")) return std::nullopt;
    return family;
}

SchematicMarkingLayout::SchematicMarkingLayout(const Record& design, const schematic::MarkingStyle& style,
                                               bool explicit_family, const text::Layout& layout,
                                               std::span<const SchematicUserFieldRow> users)
    : style_(style), explicit_family_(explicit_family), override_family_(explicit_family), layout_(layout) {
    const auto settings = design.child("Settings");
    if (!explicit_family_) {
        explicit_family_ = settings.has("MarkingFontName");
        style_.font_name = schematic_marking_family(design).value_or(std::u16string{});
        // The ASC writer applies a nonempty resolved family to generated rows.
        override_family_ = !style_.font_name.empty();
    }
    const auto choice = [](const Tuple& fields) {
        return Choice{std::get<std::int64_t>(fields.front()),
            fields.size() == 3 ? std::get<std::int64_t>(fields[1]) : 0,
            std::get<std::int64_t>(fields.back())};
    };
    // A global Common setting has no enclosing marking choice. Resolve it
    // against the same defaults as a newly created schematic.
    static const auto defaults = [&] {
        const auto seed = default_schematic_document();
        const auto& model = std::ranges::find(seed.children, "Schematic", &ChildInit::name)->record;
        std::array<Choice, definitions.size()> result;
        for (std::size_t i = 0; i != definitions.size(); ++i) {
            const auto found = std::ranges::find(model.values, definitions[i].global, &NamedValue::name);
            result[i] = choice(std::get<Tuple>(found->value));
        }
        return result;
    }();
    for (std::size_t i = 0; i != definitions.size(); ++i) {
        const auto fields = std::get<Tuple>(design.get(definitions[i].global));
        const auto current = choice(fields);
        choices_[i] = {current.state ? current.state : defaults[i].state, current.suffix ? current.suffix : defaults[i].suffix,
            current.position ? current.position : defaults[i].position};
    }
    for (const auto& row : users)
        user_choices_.try_emplace(row.choice.key, Choice{row.choice.show ? row.choice.show : 2, 0,
            row.choice.align ? row.choice.align : automatic});
}

const std::u16string* SchematicMarkingLayout::family_override() const {
    return override_family_ ? &style_.font_name : nullptr;
}

SchematicCaptionPlan SchematicMarkingLayout::project(const Record& part, std::span<const Record> shapes,
        SchematicMarkingPrecision precision) const {
    SchematicCaptionPlan result;
    if (!part.boolean("Enabled")) return result;
    const auto users = schematic_children(part, "UserFields", "UserField");
    const auto kind_count = first_user_kind + static_cast<std::int64_t>(users.size());
    std::vector<std::optional<std::size_t>> matches(static_cast<std::size_t>(kind_count));
    for (std::size_t index = 0; index != shapes.size(); ++index) {
        const auto& shape = shapes[index];
        const auto kind = shape.integer("FontType");
        const bool generated = shape.boolean("MarkingGenerated");
        if (generated && kind >= kind_count) result.hidden.push_back(index);
        if (kind >= 0 && kind < kind_count && (generated || (shape.boolean("Enabled") && shape.integer("Type") == 10)))
            matches[static_cast<std::size_t>(kind)] = index;
    }

    std::vector<Request> requests;
    const auto request = [&](std::int64_t kind, Choice common, std::int64_t state, std::int64_t position,
                             std::int64_t suffix, auto text_and_anchor) {
        const auto slot = matches[static_cast<std::size_t>(kind)];
        if (slot && !shapes[*slot].boolean("MarkingGenerated")) return;
        if ((state ? state : common.state) == 2) {
            if (slot) result.hidden.push_back(*slot);
            return;
        }
        auto [text, anchor, show_part] = text_and_anchor(suffix ? suffix : common.suffix);
        requests.push_back({kind, position ? position : common.position, slot, std::move(text), anchor, show_part});
    };
    for (std::size_t index = 0; index != definitions.size(); ++index) {
        const auto& definition = definitions[index];
        const auto local = std::get<Tuple>(part.get(definition.local));
        const bool named = index < 2;
        request(definition.kind, choices_[index], std::get<std::int64_t>(local[0]), std::get<std::int64_t>(local[named ? 2 : 1]),
                named ? std::get<std::int64_t>(local[1]) : 0, [&](std::int64_t suffix) {
            auto text = std::get<std::u16string>(part.get(definition.text, u""));
            bool show_part = false;
            if (named && suffix == 1 && part.boolean("AllowParts")) {
                const auto ending = part.text(index == 0 ? "PartDescriptor" : "PartName");
                show_part = ending.find_first_not_of(u' ') != std::u16string::npos;
                if (show_part) {
                    if (index == 0) text.append(u".").append(ending);
                    else text.append(u" (").append(ending).append(u")");
                }
            }
            const auto first = local.size() - 5;
            return std::tuple{std::move(text), Anchor{{number(local[first + 2]), number(local[first + 3])},
                number(local.back()), std::get<std::int64_t>(local[first]), std::get<std::int64_t>(local[first + 1])}, show_part};
        });
    }
    for (std::size_t index = 0; index != users.size(); ++index) {
        const auto& field = users[index];
        const auto common = user_choices_.find(user_field_label_key(placed_user_field_name(field)));
        request(first_user_kind + static_cast<std::int64_t>(index),
                common == user_choices_.end() ? Choice{2, 0, automatic} : common->second,
                field.integer("Show"), field.integer("Align"), 0, [&](std::int64_t) {
            return std::tuple{field.text("Value"), Anchor{{field.number("X"), field.number("Y")}, field.number("Angle"),
                field.integer("Horz"), field.integer("Vert")}, false};
        });
    }
    std::ranges::sort(result.hidden);
    if (requests.empty()) return result;

    std::ranges::stable_sort(requests, {}, [](const Request& request) { return request.position == automatic; });
    const SymbolEdges edges(part, precision.length);
    auto style = style_;
    if (part.boolean("CustomMarkingFont")) style.font_size = part.number("MarkingFontSize");
    auto measurement = marking_metrics(style.vector ? style : style_);
    measurement.size = projected(precision.font_size, measurement.size);
    measurement.width = projected(precision.length, measurement.width);
    measurement.scale = projected(precision.length, measurement.scale);
    measurement.monospaced = precision.monospaced && measurement.monospaced;
    double column_extension = edges.pin_lengths[2];
    std::int64_t previous = 0;
    Anchor previous_anchor{};
    std::size_t next_vacant = 0, next_new = shapes.size();
    for (std::size_t ordinal = 0; ordinal != requests.size(); ++ordinal) {
        auto& item = requests[ordinal];
        auto appearance = style;
        if (item.slot && style.font_name.empty() && !explicit_family_)
            appearance.font_name = shapes[*item.slot].text("FontName");
        measurement.family = appearance.font_name;
        auto position = item.position;
        Anchor anchor{};
        if (position == automatic && ordinal > 1) {
            const auto height = layout_.marking(item.text, measurement).height;
            if (previous == 5) column_extension += height * 1.2;
            anchor = {{edges.half_width + column_extension + height / 3.,
                -edges.half_height + height / 3. + height * 1.5 * static_cast<double>(ordinal - 2)}, 0, -1, -1};
            position = -1;
        } else if (position == explicit_position) {
            anchor = item.explicit_anchor;
            anchor.point.x = projected(precision.length, anchor.point.x);
            anchor.point.y = projected(precision.length, anchor.point.y);
            anchor.angle = static_cast<double>(quarter_turns(anchor.angle, 4. * right_angle)) * right_angle;
        } else {
            if (position == automatic) {
                if (ordinal == 1) position = second_edge(previous, previous_anchor);
                else position = edges.free_edge(edges.half_height > edges.half_width &&
                    layout_.marking(item.text, measurement).width > 2. * edges.half_width);
            }
            anchor = edges.place(position);
        }
        std::size_t slot;
        if (item.slot) slot = *item.slot;
        else {
            while (next_vacant < shapes.size() && (!vacant(shapes[next_vacant],
                std::ranges::binary_search(result.hidden, next_vacant)) ||
                std::ranges::any_of(requests, [&](const Request& r) { return r.slot == next_vacant; }))) ++next_vacant;
            slot = next_vacant < shapes.size() ? next_vacant++ : next_new++;
        }
        result.captions.push_back({slot, item.kind, std::move(item.text), std::move(appearance), anchor.point, anchor.angle,
            anchor.horizontal, anchor.vertical, item.show_part, !item.slot});
        previous = position;
        previous_anchor = anchor;
    }
    std::ranges::sort(result.captions, {}, &SchematicCaption::slot);
    return result;
}

} // namespace diptrace::detail
