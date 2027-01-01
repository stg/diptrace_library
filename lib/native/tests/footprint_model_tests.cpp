#include <diptrace/detail/footprint_model.hpp>

#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) { ++checks; if (!valid) throw std::runtime_error("footprint model check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false; try { action(); } catch (const Error&) { rejected = true; } check(rejected);
}
FieldDefinition number(std::string name) { return {std::move(name), FieldKind::number, true}; }
std::shared_ptr<const Schema> schema() {
    RecordDefinition group{"PatternLocalGroup", {{"Enabled", FieldKind::boolean, true}}, {}, {}, {
        {"X", Calculation::function, {}, {}, 0, Null{}, detail::footprint_group_coordinate},
        {"Y", Calculation::function, {}, {}, 0, Null{}, detail::footprint_group_coordinate}}};
    group.reference_inputs = {"Enabled"};
    const ReferenceDefinition membership{"Group", {"PatternLocalGroup"}, "Pattern", false, {}, detail::validate_footprint_group};
    RecordDefinition pad{"LibraryPad", {{"PadShape_New", FieldKind::integer, true}, number("X"), number("Y"),
        number("PadWidth_New"), number("PadHeight_New"), number("PadAngle"), number("PadCorner"),
        number("PadShape_X"), number("PadShape_Y"), {"SurfacePad", FieldKind::boolean, true}},
        {{"PadPoints_New", {"Points"}, 0, 1}}, {membership}, {}};
    RecordDefinition shape{"LibraryPatternDrawing", {{"Type", FieldKind::integer, true}}, {{"Points_New", {"Points"}, 1, 1}},
        {membership, {"Pad", {"LibraryPad"}, "Pattern", false, {}, detail::validate_drawing_pad}}, {}};
    RecordDefinition hole{"LibraryHole", {number("X"), number("Y"), number("Diam"), {"Enabled", FieldKind::boolean, true}}, {}, {membership}, {}};
    RecordDefinition dimension{"LibraryDimension", {number("X1"), number("Y1"), number("X2"), number("Y2"), number("XD"), number("YD"),
        {"Enabled", FieldKind::boolean, true}}, {}, {membership}, {}};
    RecordDefinition connection{"PatternInternalConnection", {}, {}, {
        {"Pad1", {"LibraryPad"}, "Pattern", false, {}, detail::validate_internal_pad},
        {"Pad2", {"LibraryPad"}, "Pattern", false, {}, detail::validate_internal_pad}}, {}};
    std::vector<RecordDefinition> records;
    records.push_back({"Root", {}, {{"Pattern", {"Pattern"}, 1, std::nullopt}}, {}, {}});
    records.push_back({"Pattern", {}, {{"Pads", {"Pads"}, 1, 1}, {"OtherPads", {"Pads"}, 0, 1},
        {"Shapes", {"Shapes"}, 1, 1}, {"Holes", {"Holes"}, 1, 1}, {"Dimensions", {"Dimensions"}, 1, 1},
        {"Pattern_Groups", {"Groups"}, 1, 1}, {"InternalConnections", {"Connections"}, 1, 1}}, {}, {}});
    records.push_back({"Pads", {}, {{"Pad", {"LibraryPad"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Shapes", {}, {{"Shape", {"LibraryPatternDrawing"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Holes", {}, {{"Hole", {"LibraryHole"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Dimensions", {}, {{"Dimension", {"LibraryDimension"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Groups", {}, {{"pt", {"PatternLocalGroup"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Connections", {}, {{"IntCon", {"PatternInternalConnection"}, 0, std::nullopt}}, {}, {}});
    records.push_back({"Point", {number("X"), number("Y")}, {}, {}, {}});
    records.push_back({"Points", {}, {{"pt", {"Point"}, 0, std::nullopt}}, {}, {}});
    for (auto* definition : {&group, &pad, &shape, &hole, &dimension, &connection}) records.push_back(std::move(*definition));
    return std::make_shared<Schema>(std::move(records));
}
RecordInit pad() {
    return {"LibraryPad", {{"PadShape_New", std::int64_t{0}}, {"X", 10.}, {"Y", 20.}, {"PadWidth_New", 4.}, {"PadHeight_New", 2.},
        {"PadAngle", 0.}, {"PadCorner", 0.}, {"PadShape_X", 0.}, {"PadShape_Y", 0.}, {"SurfacePad", false}}, {}};
}
RecordInit points() {
    return {"Points", {}, {{"pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}}}, {"pt", {"Point", {{"X", 2.}, {"Y", 4.}}, {}}}}};
}
RecordInit pattern() {
    RecordInit result{"Pattern", {}, {}};
    result.children.push_back({"Pads", {"Pads", {}, {{"Pad", pad()}}}});
    result.children.push_back({"OtherPads", {"Pads", {}, {}}});
    result.children.push_back({"Shapes", {"Shapes", {}, {{"Shape", {"LibraryPatternDrawing", {{"Type", std::int64_t{2}}}, {{"Points_New", points()}}}}}}});
    result.children.push_back({"Holes", {"Holes", {}, {{"Hole", {"LibraryHole", {{"X", -5.}, {"Y", 10.}, {"Diam", 2.}, {"Enabled", true}}, {}}}}}});
    result.children.push_back({"Dimensions", {"Dimensions", {}, {{"Dimension", {"LibraryDimension", {{"X1", 1.}, {"Y1", 2.}, {"X2", 3.},
        {"Y2", 4.}, {"XD", 2.}, {"YD", 7.}, {"Enabled", true}}, {}}}}}});
    result.children.push_back({"Pattern_Groups", {"Groups", {}, {{"pt", {"PatternLocalGroup", {{"Enabled", true}}, {}}}}}});
    result.children.push_back({"InternalConnections", {"Connections", {}, {{"IntCon", {"PatternInternalConnection", {}, {}}}}}});
    return result;
}
std::optional<geometry::Bounds> text_fixture(const Record&) { return geometry::Bounds{-30, -20, -10, -5}; }
}

int main() {
    try {
        Document document(schema(), {"Root", {}, {{"Pattern", pattern()}, {"Pattern", pattern()}}});
        auto first = document.root().child("Pattern", 0), second = document.root().child("Pattern", 1);
        auto pad = first.child("Pads").child("Pad"), drawing = first.child("Shapes").child("Shape");
        auto hole = first.child("Holes").child("Hole"), dimension = first.child("Dimensions").child("Dimension");
        auto group = first.child("Pattern_Groups").child("pt"), connection = first.child("InternalConnections").child("IntCon");
        check(detail::footprint_body_bounds(first) == geometry::Bounds{-6, 0, 12, 21});
        hole.set("Enabled", false);
        check(detail::footprint_body_bounds(first) == geometry::Bounds{0, 0, 12, 21});
        hole.set("Enabled", true);
        for (auto* member : {&pad, &drawing, &hole, &dimension}) member->set("Group", group);
        check(group.number("X") == 3 && group.number("Y") == 10.5);
        drawing.set("Pad", pad); connection.set("Pad1", pad); connection.set("Pad2", pad);
        rejects<ReferenceError>([&] { group.set("Enabled", false); });
        rejects<ReferenceError>([&] { drawing.set("Pad", second.child("Pads").child("Pad")); });
        rejects<ReferenceError>([&] { pad.move_to(first.child("OtherPads"), "Pad"); });
        check(pad.parent() == first.child("Pads") && drawing.target("Pad") == pad);
        pad.set("X", 20.); check(group.number("X") == 8);
        drawing.set("Type", std::int64_t{7});
        rejects<std::out_of_range>([&] { (void)group.number("X"); }); // this intentionally minimal fixture has no text style
        const auto explicit_text = detail::footprint_group_bounds(group, text_fixture);
        check(explicit_text && explicit_text->left == -30 && explicit_text->top == -20);
        drawing.remove("Group"); check(group.number("X") == 8);
        document.validate();
        auto clone = document.clone(); clone.validate();
        auto copied = clone.root().child("Pattern");
        check(copied.child("Shapes").child("Shape").target("Pad") == copied.child("Pads").child("Pad"));
        std::cout << checks << " footprint model checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
