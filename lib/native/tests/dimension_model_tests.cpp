#include <diptrace/detail/dimension_model.hpp>

#include <array>
#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) { ++checks; if (!valid) throw std::runtime_error("dimension check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false; try { action(); } catch (const Error&) { rejected = true; } check(rejected);
}
std::shared_ptr<const Schema> schema() {
    RecordDefinition dimension{"LibraryDimension", {{"Enabled", FieldKind::boolean, true},
        {"Anchor1", FieldKind::integer, true, true}, {"Anchor2", FieldKind::integer, true, true},
        {"X1", FieldKind::number, true}, {"Y1", FieldKind::number, true}}, {}, {}, {}};
    dimension.validate = detail::validate_dimension;
    dimension.reference_inputs = {"Enabled", "Anchor1", "Anchor2"};
    dimension.references = {
        {"Attachment1", {"LibraryPad", "LibraryHole", "LibraryPatternDrawing", "PadTerminal", "Point"}, "Pattern", false, {}, detail::validate_dimension_attachment_1},
        {"Attachment2", {"LibraryPad", "LibraryHole", "LibraryPatternDrawing", "PadTerminal", "Point"}, "Pattern", false, {}, detail::validate_dimension_attachment_2},
        {"AttachmentContainer1", {"LibraryPad", "LibraryPatternDrawing", "PadTerminal"}, "Pattern", false, {}, detail::validate_dimension_container_1},
        {"AttachmentContainer2", {"LibraryPad", "LibraryPatternDrawing", "PadTerminal"}, "Pattern", false, {}, detail::validate_dimension_container_2}};
    for (const auto suffix : {"1", "2"}) for (const auto name : {"Connected", "Object", "SubObject", "Point"})
        dimension.computed.push_back({std::string(name) + suffix, Calculation::function,
            "Attachment" + std::string(suffix), name, 1, Null{}, detail::dimension_selection});
    RecordDefinition shape{"LibraryPatternDrawing", {{"Type", FieldKind::integer, true}}, {{"Points_New", {"Points"}, 1, 1}}, {}, {}};
    shape.reference_inputs = {"Type"};
    RecordDefinition terminal{"PadTerminal", {{"Type", FieldKind::integer_or_text, true}}, {{"ShapePoints", {"Points"}, 1, 1}}, {}, {}};
    terminal.reference_inputs = {"Type"};
    RecordDefinition hole{"LibraryHole", {{"Enabled", FieldKind::boolean, true}}, {}, {}, {}};
    hole.reference_inputs = {"Enabled"};
    std::vector<RecordDefinition> result{
        {"Root", {}, {{"Pattern", {"Pattern"}, 1, std::nullopt}}, {}, {}},
        {"Pattern", {}, {{"Pads", {"Pads"}, 1, 1}, {"Shapes", {"Shapes"}, 1, 1}, {"Holes", {"Holes"}, 1, 1},
            {"Dimensions", {"Dimensions"}, 0, 1}}, {}, {}},
        {"Pads", {}, {{"Pad", {"LibraryPad"}, 0, std::nullopt}}, {}, {}},
        {"Shapes", {}, {{"Shape", {"LibraryPatternDrawing"}, 0, std::nullopt}}, {}, {}},
        {"Holes", {}, {{"Hole", {"LibraryHole"}, 0, std::nullopt}}, {}, {}},
        {"Dimensions", {}, {{"Dimension", {"LibraryDimension"}, 0, std::nullopt}}, {}, {}},
        {"Points", {}, {{"pt", {"Point"}, 0, std::nullopt}}, {}, {}},
        {"Point", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}}, {}, {}, {}},
        {"LibraryPad", {}, {{"PadTerminal", {"PadTerminal"}, 0, std::nullopt}, {"PadPoints_New", {"Points"}, 1, 1}}, {}, {}}};
    for (auto* item : {&dimension, &shape, &terminal, &hole}) result.push_back(std::move(*item));
    return std::make_shared<Schema>(std::move(result));
}
RecordInit points() {
    return {"Points", {}, {{"pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}}},
        {"pt", {"Point", {{"X", 1.}, {"Y", 1.}}, {}}}, {"pt", {"Point", {{"X", 2.}, {"Y", 0.}}, {}}}}};
}
RecordInit pad() {
    return {"LibraryPad", {}, {{"PadPoints_New", points()},
        {"PadTerminal", {"PadTerminal", {{"Type", std::int64_t{0}}}, {{"ShapePoints", points()}}}},
        {"PadTerminal", {"PadTerminal", {{"Type", std::int64_t{3}}}, {{"ShapePoints", points()}}}}}};
}
RecordInit dimension() {
    return {"LibraryDimension", {{"Enabled", true}, {"Anchor1", Null{}}, {"Anchor2", Null{}}, {"X1", 12.}, {"Y1", 13.}}, {}};
}
RecordInit pattern() {
    RecordInit result{"Pattern", {}, {}};
    result.children.push_back({"Pads", {"Pads", {}, {{"Pad", pad()}, {"Pad", pad()}}}});
    result.children.push_back({"Shapes", {"Shapes", {}, {}}});
    for (const auto type : {1, 8, 9}) result.children.back().record.children.push_back({"Shape",
        {"LibraryPatternDrawing", {{"Type", std::int64_t{type}}}, {{"Points_New", points()}}}});
    result.children.push_back({"Holes", {"Holes", {}, {{"Hole", {"LibraryHole", {{"Enabled", true}}, {}}}}}});
    result.children.push_back({"Dimensions", {"Dimensions", {}, {{"Dimension", dimension()}}}});
    return result;
}
void attach(Record& dimension, std::string side, Value selected, Value anchor = Null{}, Value container = Null{}) {
    dimension.update({{"Attachment" + side, std::move(selected)}, {"Anchor" + side, std::move(anchor)},
        {"AttachmentContainer" + side, std::move(container)}});
}
UnresolvedReference missing(std::initializer_list<NamedValue> values) { return {std::vector<NamedValue>(values)}; }
void verify() {
    Document document(schema(), {"Root", {}, {{"Pattern", pattern()}, {"Pattern", pattern()}}});
    auto first = document.root().child("Pattern"), other = document.root().child("Pattern", 1);
    auto dimension = first.child("Dimensions").child("Dimension");
    auto pads = first.child("Pads"), shapes = first.child("Shapes");
    auto pad = pads.child("Pad"), line = shapes.child("Shape"), poly = shapes.child("Shape", 1);
    auto terminal = pad.child("PadTerminal", 1);
    auto vertex = poly.child("Points_New").child("pt", 1);
    auto hole = first.child("Holes").child("Hole");
    check(dimension.integer("Connected1") == -1 && dimension.integer("Point1") == 0);
    attach(dimension, "1", pad, std::int64_t{4});
    check(dimension.integer("Connected1") == 0 && dimension.integer("SubObject1") == 1 && dimension.integer("Point1") == 4);
    pads.child("Pad", 1).move_to(pads, "Pad", 0);
    check(dimension.integer("SubObject1") == 2 && dimension.target("Attachment1") == pad);
    check(pad.ordinal() == 1);
    check(dimension.number("X1") == 12 && dimension.number("Y1") == 13);
    rejects<std::invalid_argument>([&] { dimension.set("SubObject1", std::int64_t{1}); });
    rejects<ReferenceError>([&] { attach(dimension, "1", other.child("Pads").child("Pad"), std::int64_t{0}); });
    check(dimension.target("Attachment1") == pad && dimension.integer("Point1") == 4);
    attach(dimension, "2", hole, std::int64_t{-2});
    check(dimension.integer("Connected2") == 2 && dimension.integer("SubObject2") == 1 && dimension.integer("Point2") == -2);
    rejects<ReferenceError>([&] { hole.set("Enabled", false); });
    attach(dimension, "1", line, std::int64_t{0});
    check(dimension.integer("Connected1") == 1 && dimension.integer("SubObject1") == 1);
    rejects<ReferenceError>([&] { line.set("Type", std::int64_t{8}); });
    attach(dimension, "1", vertex);
    check(dimension.integer("Connected1") == 1 && dimension.integer("SubObject1") == 2 && dimension.integer("Point1") == 1);
    vertex.move_to(vertex.parent().value(), "pt", 0);
    check(dimension.integer("Point1") == 0);
    vertex.move_to(shapes.child("Shape", 2).child("Points_New"), "pt", 1);
    check(dimension.integer("SubObject1") == 3 && dimension.integer("Point1") == 1);
    rejects<ReferenceError>([&] { dimension.set("Anchor1", std::int64_t{0}); });
    rejects<ReferenceError>([&] { attach(dimension, "1", pad.child("PadPoints_New").child("pt")); });
    attach(dimension, "1", terminal, std::int64_t{0});
    check(dimension.integer("Connected1") == 3 && dimension.integer("Object1") == 2 && dimension.integer("SubObject1") == 1);
    rejects<ReferenceError>([&] { dimension.set("Anchor1", std::int64_t{1}); });
    auto polygon_vertex = terminal.child("ShapePoints").child("pt", 1);
    attach(dimension, "1", polygon_vertex);
    check(dimension.integer("Object1") == 2 && dimension.integer("SubObject1") == 1 && dimension.integer("Point1") == 2);
    polygon_vertex.move_to(polygon_vertex.parent().value(), "pt", 0);
    terminal.move_to(pad, "PadTerminal", 0);
    check(dimension.integer("SubObject1") == 0 && dimension.integer("Point1") == 1);
    rejects<ReferenceError>([&] { terminal.set("Type", std::int64_t{0}); });
    dimension.set("Enabled", false);
    check(!dimension.boolean("Enabled") && dimension.target("Attachment1") == polygon_vertex &&
          dimension.target("Attachment2") == hole);
    dimension.set("Enabled", true);
    rejects<ReferenceError>([&] { dimension.move_to(other.child("Dimensions"), "Dimension"); });
    rejects<ReferenceError>([&] { pad.move_to(other.child("Pads"), "Pad"); });
    attach(dimension, "1", missing({{"Connected", std::int64_t{1}}, {"Point", std::int64_t{99}}}), Null{}, poly);
    check(dimension.integer("SubObject1") == 2 && dimension.integer("Point1") == 99);
    poly.move_to(shapes, "Shape", 0);
    check(dimension.integer("SubObject1") == 1 && dimension.integer("Point1") == 99);
    rejects<ReferenceError>([&] { poly.set("Type", std::int64_t{1}); });
    rejects<ReferenceError>([&] { attach(dimension, "1", missing({{"Connected", std::int64_t{1}}, {"SubObject", std::int64_t{2}},
        {"Point", std::int64_t{99}}}), Null{}, poly); });
    check(dimension.integer("SubObject1") == 1);
    auto clone = document.clone();
    auto copied = clone.root().child("Pattern");
    auto copied_dimension = copied.child("Dimensions").child("Dimension");
    check(copied_dimension.target("AttachmentContainer1") == copied.child("Shapes").child("Shape"));
    check(copied_dimension.target("Attachment2") == copied.child("Holes").child("Hole"));
    attach(dimension, "1", missing({{"Connected", std::int64_t{3}}, {"Point", std::int64_t{99}}}), Null{}, terminal);
    check(dimension.integer("Object1") == 2 && dimension.integer("SubObject1") == 0 && dimension.integer("Point1") == 99);
    attach(dimension, "1", missing({{"Connected", std::int64_t{3}}, {"SubObject", std::int64_t{77}}, {"Point", std::int64_t{2}}}), Null{}, pad);
    check(dimension.integer("Object1") == 2 && dimension.integer("SubObject1") == 77 && dimension.integer("Point1") == 2);
    attach(dimension, "1", missing({{"Connected", std::int64_t{0}}, {"SubObject", std::int64_t{779}}, {"Point", std::int64_t{0}}}));
    check(dimension.integer("Connected1") == 0 && dimension.integer("SubObject1") == 779);
    attach(dimension, "2", Null{});
    rejects<ReferenceError>([&] { dimension.move_to(other.child("Dimensions"), "Dimension"); });
    attach(dimension, "1", Null{});
    dimension.move_to(other.child("Dimensions"), "Dimension");
    check(dimension.parent() == other.child("Dimensions") && dimension.integer("Connected1") == -1);
    dimension.set("Enabled", false);
    check(!dimension.boolean("Enabled"));
    document.validate(); clone.validate();
}
void unavailable_subtree_scope() {
    Document document(schema(), {"Root", {}, {{"Pattern", pattern()}, {"Pattern", pattern()}}});
    auto first = document.root().child("Pattern"), other = document.root().child("Pattern", 1);
    auto collection = first.child("Dimensions"), dimension = collection.child("Dimension");
    attach(dimension, "1", missing({{"Connected", std::int64_t{0}}, {"SubObject", std::int64_t{779}}, {"Point", std::int64_t{0}}}));
    other.child("Dimensions").erase();
    rejects<ReferenceError>([&] { collection.move_to(other, "Dimensions"); });
    rejects<ReferenceError>([&] { collection.detach(); });
    check(collection.parent() == first && dimension.integer("SubObject1") == 779);
    attach(dimension, "1", Null{});
    collection.move_to(other, "Dimensions");
    check(collection.parent() == other);
    document.validate();
}
}
int main() {
    try { verify(); unavailable_subtree_scope(); std::cout << checks << " dimension model checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
