#pragma once

#include <diptrace/detail/library_xml_input.hpp>

namespace diptrace::detail::xml_symbol {

#include "generated/symbol_xml_vocabulary.inc"

struct PinFont { double size = 6., width = -1., scale = 1.; bool mono = false; };

inline std::int64_t choice(XMLFields& fields, std::string_view name, std::span<const std::string_view> labels,
                           std::optional<std::string_view> negative = {}) {
    const auto value = fields.take(name);
    return value ? value->choice(labels, negative) : 0;
}

inline geometry::Point required_point(XMLFields& fields, LengthScale units) {
    return units.from_xml({fields.required("X").number(), fields.required("Y").number()});
}

inline std::int64_t group_key(XMLFields& fields, std::int64_t fallback, xml::Position at) {
    const bool identified = fields.has("Id");
    const auto id = fields.integer("Id", fallback);
    const auto key = fields.integer("Number", id);
    if (identified && id != key) throw xml::Error(at, "conflicting local group keys");
    return key;
}

inline std::vector<NamedValue> text_fields(XMLFields& fields, LengthScale units, bool physical_width) {
    constexpr std::string_view horz[]{"Center", "Right", "Left"}, vert[]{"Center", "Bottom", "Top"};
    const auto nominal = fields.number("FontSize", 6);
    if (const auto value = fields.take("TextWidth")) (void)value->number();
    if (const auto value = fields.take("TextHeight")) (void)value->number();
    return {{"VectorFont", fields.boolean("FontVector", true)}, {"FontSize", fields.number("FontSizeFloat", nominal)},
        {"FontMono", fields.boolean("FontMono", false)}, {"FontScale", fields.number("FontScale", 1)},
        {"LineSpacing", fields.number("LineSpacing", 1.2)},
        {"FontWidth", xml_font_stroke(fields.number("FontWidth", -1), units, physical_width)},
        {"FontColor", fields.integer("FontColor", 0)}, {"UserField", choice(fields, "TextShow", text_show)},
        {"FontName", fields.text("FontName", u"")}, {"TextAngle", fields.number("Angle", 0)},
        {"TextHorz", choice(fields, "HorzAlign", horz, horz[2])}, {"TextVert", choice(fields, "VertAlign", vert, vert[2])},
        {"TextAlign", choice(fields, "TextAlign", horz, horz[2])}};
}

inline PinFont read_pin_font(XMLFields& fields, LengthScale units, bool physical_width) {
    const auto nominal = fields.number("Size", 6.);
    return {fields.number("FontSizeFloat", nominal), xml_font_stroke(fields.number("Width", -1.), units, physical_width),
        fields.number("Scale", 1.), fields.boolean("FontMono", false)};
}

inline std::vector<NamedValue> read_pin_fields(XMLFields& fields, LengthScale units, PinFont font) {
    const auto p = required_point(fields, units);
    const auto number_shift = units.from_xml({fields.number("NumXShift", 0.), fields.number("NumYShift", 0.)});
    const auto name_shift = units.from_xml({fields.number("NameXShift", 0.), fields.number("NameYShift", 0.)});
    constexpr std::string_view orientations[]{"0", "90", "180", "270"};
    const auto orientation = fields.take("Orientation");
    if (orientation) (void)orientation->number();
    return {{"X", p.x}, {"Y", p.y}, {"Type", choice(fields, "Type", pin_types)},
        {"ElectricType", choice(fields, "ElectricType", electric_types)}, {"Orientation", orientation ? orientation->choice(orientations) : 0},
        {"Locked", fields.boolean("Locked", false)}, {"Length", units.to_shared(fields.number("Length", 0.))},
        {"ShowName", fields.boolean("ShowName", true)}, {"PinNumXShift", number_shift.x}, {"PinNumYShift", number_shift.y},
        {"PinNameXShift", name_shift.x}, {"PinNameYShift", name_shift.y}, {"SignalDelay", fields.number("SignalDelay", 0.)},
        {"PinNumRotate", fields.integer("NumOrientation", 0)}, {"PinNameRotate", fields.integer("NameOrientation", 0)},
        {"ModelSig", fields.text("SpiceSignal", u"")}, {"Name", fields.text("Name", u"")}, {"StringNumber", fields.text("PadNumber", u"")},
        {"NameFontSize", font.size}, {"NameFontWidth", font.width}, {"NameFontScale", font.scale}, {"NameFontMono", font.mono}};
}

} // namespace diptrace::detail::xml_symbol
