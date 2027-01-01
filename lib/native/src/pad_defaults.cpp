#include "pad_defaults.hpp"

#include <array>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {

template<class Rows, class Node>
bool matches_defaults(Rows& rows, const Node& p, const Node& pad,
        std::string_view pt, std::string_view pp, bool mirrored, std::optional<double> style_drill) {
    const auto near = [&](std::string_view left_type, const Node& left, std::string_view left_field,
                          std::string_view right_type, const Node& right, std::string_view right_field, double tolerance, double sign = 1.) {
        const auto a = rows.get(left_type, left, left_field), b = rows.get(right_type, right, right_field);
        if (std::holds_alternative<Null>(a) || std::holds_alternative<Null>(b))
            return std::holds_alternative<Null>(a) && std::holds_alternative<Null>(b);
        const auto real = [](const Value& value) {
            if (const auto* whole = std::get_if<std::int64_t>(&value)) return static_cast<double>(*whole);
            return std::get<double>(value);
        };
        return std::abs(real(a) - sign * real(b)) <= tolerance;
    };
    const auto same_points = [&](const Node& left, std::string_view left_kind, const Node& right, std::string_view right_kind,
                                 double sign, double tolerance) {
        const auto a = rows.child(left, left_kind), b = rows.child(right, right_kind);
        const auto aa = a ? rows.children(*a, "pt") : std::vector<Node>{}, bb = b ? rows.children(*b, "pt") : std::vector<Node>{};
        if (aa.size() != bb.size()) return false;
        for (std::size_t i = 0; i < aa.size(); ++i)
            if (!near("Point", aa[i], "X", "Point", bb[i], "X", tolerance, sign)
                || !near("Point", aa[i], "Y", "Point", bb[i], "Y", tolerance)) return false;
        return true;
    };
    const auto kind = rows.integer(pp, pad, "PadShape_New");
    const auto surface = rows.boolean(pp, pad, "SurfacePad");
    if (kind != rows.integer(pt, p, "PadShape") || surface != rows.boolean(pt, p, "SurfacePad") ||
        !near(pp, pad, "PadWidth_New", pt, p, "PadWidth", .001) || !near(pp, pad, "PadHeight_New", pt, p, "PadHeight", .001)) return false;
    if (kind == 2 && !near(pp, pad, "PadCorner", pt, p, "PadCorner", .001)) return false;
    if (!surface) {
        const auto drill_type = rows.integer(pp, pad, "PadHoleType");
        if (drill_type != rows.integer(pt, p, "PadHoleType")) return false;
        const auto same_drill = [&](std::string_view field) {
            if (!style_drill) return near(pp, pad, field, pt, p, field, .001);
            // A selected static via stores the drill on its style. The
            // footprint default remains the drill against which Standard is checked.
            return std::abs(*style_drill - rows.number(pt, p, field)) <= .001;
        };
        if (!same_drill("PadHole") || (drill_type > 0 && !same_drill("PadHoleH"))) return false;
    }
    const auto sign = mirrored ? -1. : 1.;
    if (!near(pp, pad, "PadShape_X", pt, p, "PadShape_X", .001, sign) || !near(pp, pad, "PadShape_Y", pt, p, "PadShape_Y", .001) ||
        (kind == 3 && !same_points(pad, "PadPoints_New", p, "PadPoints", sign, .001))) return false;
    const std::array<std::string_view, 4> pad_masks{"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"};
    const std::array<std::string_view, 4> default_masks{"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"};
    std::array<std::int64_t, 4> states{};
    for (std::size_t i = 0; i < 4; ++i) {
        states[i] = rows.integer(pp, pad, pad_masks[i]);
        if (states[i] != rows.integer(pt, p, default_masks[mirrored ? (i ^ 1u) : i])) return false;
    }
    if ((states[0] < 2 || states[1] < 2) && !near(pp, pad, "CustomSwell_New", pt, p, "CustomSwell_New", .003)) return false;
    if ((states[2] < 2 || states[3] < 2) && !near(pp, pad, "CustomShrink_New", pt, p, "CustomShrink_New", .003)) return false;
    if (states[2] == 3 || states[3] == 3) for (const auto name : {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"})
        if (!near(pp, pad, name, pt, p, name, .003)) return false;
    const auto actual = rows.children(pad, "PadTerminal"), expected = rows.children(p, "PadTerminal");
    if (actual.size() != expected.size()) return false;
    const auto turn = 2 * std::numbers::pi;
    const auto normalized = [turn](double angle) { auto value = std::fmod(angle, turn); return value < 0 ? value + turn : value; };
    for (std::size_t i = 0; i < actual.size(); ++i) {
        const auto type = rows.integer("PadTerminal", actual[i], "Type");
        if (type != rows.integer("PadTerminal", expected[i], "Type") || !near("PadTerminal", actual[i], "X", "PadTerminal", expected[i], "X", .003, sign)) return false;
        for (const auto name : {"Y", "ShapeWidth", "ShapeHeight"}) if (!near("PadTerminal", actual[i], name, "PadTerminal", expected[i], name, .003)) return false;
        if (type == 2 && !near("PadTerminal", actual[i], "ShapeCorner", "PadTerminal", expected[i], "ShapeCorner", .003)) return false;
        if (std::abs(normalized(rows.number("PadTerminal", actual[i], "Angle")) - normalized(sign * rows.number("PadTerminal", expected[i], "Angle"))) > std::numbers::pi / 360) return false;
        if (type == 3 && !same_points(actual[i], "ShapePoints", expected[i], "ShapePoints", sign, .003)) return false;
    }
    return true;
}

struct RecordRows {
    Value get(std::string_view, const Record& row, std::string_view field) const { return row.get(field); }
    std::int64_t integer(std::string_view, const Record& row, std::string_view field) const { return row.integer(field); }
    bool boolean(std::string_view, const Record& row, std::string_view field) const { return row.boolean(field); }
    double number(std::string_view, const Record& row, std::string_view field) const { return row.number(field); }
    auto children(const Record& row, std::string_view kind) const { return row.children(kind); }
    std::optional<Record> child(const Record& row, std::string_view kind) const {
        return row.child_count(kind) ? std::optional{row.child(kind)} : std::nullopt;
    }
};
} // namespace

bool matches_pad_defaults(LibraryImport& rows, LibraryImport::Node pattern, LibraryImport::Node pad,
        std::string_view pattern_type, std::string_view pad_type, bool mirrored, std::optional<double> style_drill) {
    return matches_defaults(rows, pattern, pad, pattern_type, pad_type, mirrored, style_drill);
}

bool matches_pad_defaults(const Record& pattern, const Record& pad, bool mirrored) {
    const RecordRows rows;
    return matches_defaults(rows, pattern, pad, {}, {}, mirrored, {});
}

} // namespace diptrace::detail
