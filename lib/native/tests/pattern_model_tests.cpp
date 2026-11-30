#include <diptrace/pattern.hpp>
#include <diptrace/detail/text_model.hpp>

#include <cmath>
#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) { ++checks; if (!valid) throw std::runtime_error("pattern model check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false; try { action(); } catch (const Error&) { rejected = true; } check(rejected);
}
Record add(Document& document, const Record& parent, std::string_view name, RecordInit value) {
    auto result = document.create(value); auto owner = parent; owner.append(name, result); return result;
}
void actual_model() {
    auto document = pattern::new_library(u"Live", u"Native editing");
    auto library = document.root().child("Library");
    check(library.type() == "PatternLibrary" && library.text("Name") == u"Live");
    auto footprint = add(document, library.child("Patterns"), "Pattern", pattern::new_pattern(u"Example"));
    check(footprint.number("Width") == .0001 && footprint.number("Height") == .0001);
    check(footprint.integer("PadTerminalCount") == 0 && footprint.integer("Pattern_CategoryIndex") == -1);
    check(std::get<Tuple>(footprint.get("Verification")).size() == 4);
    auto first = add(document, footprint.child("Pads"), "Pad", pattern::new_pad(u"1", u"First", 2, 4));
    auto second = add(document, footprint.child("Pads"), "Pad", pattern::new_pad(u"2", u"Second", 8, 4));
    first.update({{"PadWidth_New", 2.}, {"PadHeight_New", 4.}});
    second.update({{"PadWidth_New", 2.}, {"PadHeight_New", 4.}});
    check(footprint.number("Width") == 8 && footprint.number("Height") == 4);
    second.set("PadWidth_New", 6.);
    check(footprint.number("Width") == 10);
    second.set("PadWidth_New", 2.);
    rejects<std::invalid_argument>([&] { footprint.set("Width", 99.); });
    rejects<std::invalid_argument>([&] { footprint.remove("Height"); });
    check(footprint.number("Width") == 8 && footprint.number("Height") == 4);
    check(first.integer("Id") == 1 && second.integer("Id") == 2 && first.integer("GroupId") == -1);
    auto group = add(document, footprint.child("Pattern_Groups"), "pt", pattern::new_group());
    first.set("Group", group);
    check(group.number("X") == 2 && group.number("Y") == 4);
    first.set("X", 6.);
    check(group.number("X") == 6);
    rejects<ReferenceError>([&] { group.set("Enabled", false); });
    auto shape = add(document, footprint.child("Shapes"), "Shape", pattern::new_drawing());
    check(shape.has("Width") && !shape.has("FontSize"));
    shape.set("Pad", second);
    second.move_to(footprint.child("Pads"), "Pad", 0);
    check(shape.integer("PadId") == 1 && shape.target("Pad") == second && first.integer("Id") == 2);
    auto text = add(document, footprint.child("Shapes"), "Shape", pattern::new_drawing(7));
    check(text.has("FontSize") && !text.has("Width"));
    (void)add(document, text.child("Points_New"), "pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}});
    auto row = add(document, text.child("TextLine"), "pt", {"TextLine", {{"Text", u"A"}}, {}});
    text.set("Group", group);
    const auto initial = *detail::footprint_text_bounds(text);
    check(std::isfinite(group.number("X")) && std::isfinite(group.number("Y")));
    row.set("Text", u"A longer line");
    check(detail::footprint_text_bounds(text)->width() > initial.width());
    check(text.child("Points_New").child("pt").number("X") == 0);
    auto connection = add(document, footprint.child("InternalConnections"), "IntCon", pattern::new_internal_connection());
    connection.update({{"Pad1", first}, {"Pad2", second}});
    check(connection.integer("X") == 2 && connection.integer("Y") == 1);
    auto dimension = add(document, footprint.child("Dimensions"), "Dimension", pattern::new_dimension());
    dimension.update({{"Attachment1", first}, {"Anchor1", std::int64_t{0}}});
    check(dimension.integer("Connected1") == 0 && dimension.integer("SubObject1") == 2);
    check(dimension.number("X1") == 0 && dimension.number("Y1") == 0);
    auto category = add(document, library.child("Categories"), "Category",
        {"CatalogCategory", {{"Name", u"Passive"}, {"Index", std::int64_t{80}}}, {}});
    auto type = add(document, category, "Type", {"CatalogType", {{"Name", u"Resistor"}, {"Index", std::int64_t{200}}}, {}});
    auto subtype = add(document, type, "Subtype", {"CatalogSubtype", {{"Name", u"Array"}, {"Index", std::int64_t{500}}}, {}});
    footprint.set("Category", category);
    auto classification = add(document, footprint.child("Pattern_CategoryTypes"), "CategoryType", {"LibraryClassification", {}, {}});
    classification.update({{"TypeIndex", std::int64_t{200}}, {"SubTypeIndex", std::int64_t{500}}});
    check(classification.target("TypeDefinition") == type && classification.target("SubTypeDefinition") == subtype);
    category.set("Name", u"Renamed"); subtype.set("Name", u"Changed");
    check(footprint.text("Pattern_CategoryName") == u"Renamed" && classification.text("SubType") == u"Changed");
    shape.set("Pad", UnresolvedReference{{{"Index", std::int64_t{77}}}});
    check(shape.integer("UnresolvedPadId") == 77 && shape.integer("PadId") == 77);
    shape.set("Pad", first);
    check(!shape.has("UnresolvedPadId") && shape.integer("PadId") == 2);
    rejects<std::invalid_argument>([&] { (void)add(document, shape, "UnresolvedKeys", {"UnresolvedKeys", {}, {}}); });
    auto clone = document.clone();
    auto copied = clone.root().child("Library").child("Patterns").child("Pattern");
    check(copied.child("Shapes").child("Shape").target("Pad") == copied.child("Pads").child("Pad", 1));
    check(copied.target("Category") == clone.root().child("Library").child("Categories").child("Category"));
    check(copied.child("Pattern_Groups").child("pt").number("X") == group.number("X"));
    document.validate(); clone.validate();
}
void live_body_size() {
    auto document = pattern::new_library();
    auto p = add(document, document.root().child("Library").child("Patterns"), "Pattern", pattern::new_pattern());
    auto line = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(1));
    (void)add(document, line.child("Points_New"), "pt", {"Point", {{"X", -5.}, {"Y", -2.}}, {}});
    auto end = add(document, line.child("Points_New"), "pt", {"Point", {{"X", 10.}, {"Y", 8.}}, {}});
    check(p.number("Width") == 15 && p.number("Height") == 10);
    end.set("X", 20.);
    check(p.number("Width") == 25 && p.number("Height") == 10);
    line.set("Width", 100.);
    check(p.number("Width") == 25); // A drawing stroke does not enlarge the body.
    auto text = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(7));
    (void)add(document, text.child("Points_New"), "pt", {"Point", {{"X", 1e6}, {"Y", 1e6}}, {}});
    auto dimension = add(document, p.child("Dimensions"), "Dimension", pattern::new_dimension());
    dimension.update({{"X1", 1e6}, {"Y1", 1e6}});
    check(p.number("Width") == 25 && p.number("Height") == 10);
    auto hole = add(document, p.child("Holes"), "Hole", {"LibraryHole", {{"Enabled", true}, {"Locked", false},
        {"X", 30.}, {"Y", 0.}, {"Diam", 3.}, {"HoleDiam", 1.}}, {}});
    check(p.number("Width") == 36.5);
    hole.detach();
    check(p.number("Width") == 25);
    document.validate();
}
}
int main() {
    try { actual_model(); live_body_size(); std::cout << checks << " real pattern model checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
