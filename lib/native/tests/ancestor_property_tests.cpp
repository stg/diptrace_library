#include <diptrace/validation.hpp>

#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("owner property check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool caught = false;
    try { action(); } catch (const Exception&) { caught = true; }
    check(caught);
}

void validate_owner(const ValidationView& view, const Record& owner) {
    for (const auto& part : view.children(owner, "Part"))
        if (view.number(part, "Value") > view.number(owner, "Limit"))
            throw std::invalid_argument("part value exceeds the owner's limit");
}
void validate_part(const ValidationView& view, const Record& part) {
    if (const auto owner = view.parent(part))
        if (view.number(part, "Value") > view.number(*owner, "Limit"))
            throw std::invalid_argument("part value exceeds the owner's limit");
}
std::shared_ptr<const Schema> schema() {
    RecordDefinition owner{"Component", {{"Name", FieldKind::text, true}, {"Limit", FieldKind::number, true},
        {"Note", FieldKind::text}}, {{"Part", {"Part"}, 0, std::nullopt}},
        {{"Category", {"Category"}, {}, false, SelectionScope{true, {}, {}, {}, "Category"}}},
        {{"CategoryName", Calculation::selection_property, "Category", "Name", 0, u""}}};
    owner.validate = validate_owner;
    RecordDefinition part{"Part", {{"Value", FieldKind::number, true}}, {}, {}, {
        {"Name", Calculation::ancestor_property, "Component", "Name", 0, u""},
        {"OtherName", Calculation::ancestor_property, "Component", "Name", 0, u""},
        {"Limit", Calculation::ancestor_property, "Component", "Limit", 0, 0.0},
        {"Note", Calculation::ancestor_property, "Component", "Note", 0, u""},
        {"CategoryName", Calculation::ancestor_property, "Component", "CategoryName", 0, u""},
        {"Category", Calculation::ancestor_property, "Component", "Category", 0, Null{}}}};
    part.validate = validate_part;
    return std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Component", {"Component"}, 0, std::nullopt}, {"Category", {"Category"}, 0, std::nullopt}}},
        {"Category", {{"Name", FieldKind::text, true}}, {}}, std::move(owner), std::move(part)});
}
RecordInit owner(std::u16string name) {
    return {"Component", {{"Name", std::move(name)}, {"Limit", 5.0}},
        {{"Part", {"Part", {{"Value", 1.0}}, {}}}, {"Part", {"Part", {{"Value", 2.0}}, {}}}}};
}
Document document() {
    return Document(schema(), {"Root", {}, {{"Component", owner(u"First")}, {"Component", owner(u"Second")},
        {"Category", {"Category", {{"Name", u"Alpha"}}, {}}}, {"Category", {"Category", {{"Name", u"Beta"}}, {}}}}});
}
void forwarding_and_atomicity() {
    auto d = document();
    auto component = d.root().child("Component"), part = component.child("Part"), sibling = component.child("Part", 1);
    check(part.text("Name") == u"First" && !part.has("Note"));
    part.update({{"Name", u"Renamed"}, {"Limit", 10.0}, {"Value", 8.0}, {"Note", u"Shared"}});
    check(component.text("Name") == u"Renamed" && sibling.text("Name") == u"Renamed");
    check(component.number("Limit") == 10.0 && part.number("Value") == 8.0 && sibling.number("Value") == 2.0);
    check(component.text("Note") == u"Shared" && part.has("Note"));
    rejects<std::invalid_argument>([&] { part.update({{"Name", u"Invalid"}, {"Value", 11.0}}); });
    check(component.text("Name") == u"Renamed" && part.number("Value") == 8.0);
    rejects<std::invalid_argument>([&] { part.update({{"Limit", 1.0}, {"Value", 0.0}}); }); // Other part also matters.
    check(component.number("Limit") == 10.0 && part.number("Value") == 8.0);
    rejects<std::invalid_argument>([&] { part.update({{"Name", u"One"}, {"OtherName", u"Two"}}); });
    rejects<std::invalid_argument>([&] { part.update({{"Name", u"One"}, {"Name", u"Two"}}); });
    check(component.text("Name") == u"Renamed");
    part.remove("Note");
    check(!component.has("Note") && !sibling.has("Note") && part.get("Note", u"fallback") == Value{u"fallback"});
    rejects<std::invalid_argument>([&] { part.remove("Name"); });
    d.validate();
}
void selections_and_identity() {
    auto d = document();
    auto component = d.root().child("Component"), part = component.child("Part");
    auto alpha = d.root().child("Category"), beta = d.root().child("Category", 1);
    part.update({{"CategoryName", u"Alpha"}, {"Value", 3.0}});
    check(component.target("Category") == alpha && part.target("Category") == alpha && alpha.incoming().size() == 1);
    part.update({{"Value", 4.0}, {"CategoryName", u"Beta"}});
    check(component.target("Category") == beta && alpha.incoming().empty() && beta.incoming().size() == 1);
    rejects<std::invalid_argument>([&] { part.update({{"CategoryName", u"Alpha"}, {"Value", 9.0}}); });
    check(component.target("Category") == beta && alpha.incoming().empty() && beta.incoming().size() == 1);
    rejects<std::invalid_argument>([&] { part.update({{"CategoryName", u"Alpha"}, {"Category", beta}}); });
    part.update({{"CategoryName", u"Unavailable"}, {"Value", 3.0}});
    check(part.text("CategoryName") == u"Unavailable" && beta.incoming().empty());
    rejects<ReferenceError>([&] { (void)part.target("Category"); });
    part.remove("Category");
    check(!component.target("Category") && part.text("CategoryName").empty());
    d.validate();
}
void detach_move_copy() {
    auto d = document();
    auto first = d.root().child("Component"), second = d.root().child("Component", 1), part = first.child("Part");
    part.move_to(second, "Part");
    check(part.text("Name") == u"Second" && first.text("Name") == u"First");
    part.set("Name", u"Updated");
    check(second.text("Name") == u"Updated" && first.text("Name") == u"First");
    auto copy = part.copy_to(first, "Part");
    check(copy.text("Name") == u"First" && copy.number("Value") == part.number("Value"));
    auto independent = d.clone();
    independent.root().child("Component").child("Part").set("Name", u"Independent");
    check(first.text("Name") == u"First" && independent.root().child("Component").text("Name") == u"Independent");
    part.detach();
    check(part.text("Name").empty() && part.has("Name") && part.number("Limit") == 0.0);
    rejects<ReferenceError>([&] { part.update({{"Value", 4.0}, {"Name", u"Detached"}}); });
    check(part.number("Value") == 1.0);
    rejects<ReferenceError>([&] { part.remove("Name"); });
    first.append("Part", part);
    check(part.text("Name") == u"First");
    d.validate(); independent.validate();
}
void same_pool_routing() {
    FieldDefinition position{"Position", FieldKind::tuple};
    position.members = {{"X", FieldKind::number}, {"Y", FieldKind::number}};
    const auto shared = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Node", {{"Name", FieldKind::text, true}, {"Text", FieldKind::text}, position}, {{"Child", {"Node"}, 0, std::nullopt}}, {},
            {{"ParentName", Calculation::ancestor_property, "Node", "Name", 0, u""},
             {"ParentText", Calculation::ancestor_property, "Node", "Text", 0, u""},
             {"ParentPosition", Calculation::ancestor_property, "Node", "Position", 0, Tuple{0.0, 0.0}}}}});
    Document d(shared, {"Node", {{"Name", u"Parent"}, {"Position", Tuple{1.0, 2.0}}}, {{"Child", {"Node", {{"Name", u"Child"}}, {}}}}});
    auto child = d.root().child("Child");
    const auto big = std::u16string(500, u'x');
    child.update({{"Name", big}, {"ParentName", big}, {"Text", big}, {"ParentText", big}});
    check(child.text("Name") == big && d.root().text("Name") == big);
    check(child.text("Text") == big && d.root().text("Text") == big);
    check(child.member("ParentPosition", "Y") == Value{2.0});
    child.set_member("ParentPosition", "X", 3.5);
    check(d.root().member("Position", "X") == Value{3.5});
    check(d.root().member("ParentPosition", "Y") == Value{0.0}); // Detached fallback still has declared member names.
    d.validate();
}
void cycles_after_reparenting() {
    const auto shared = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Owner", {"Owner"}, 0, std::nullopt}}},
        {"Owner", {}, {{"Part", {"Part"}, 0, std::nullopt}}, {{"Chosen", {"Part"}}},
            {{"Label", Calculation::reference_property, "Chosen", "Name", 0, u"Default"}}},
        {"Part", {}, {}, {}, {{"Name", Calculation::ancestor_property, "Owner", "Label", 0, u"Detached"}}}});
    Document d(shared, {"Root", {}, {{"Owner", {"Owner", {}, {{"Part", {"Part", {}, {}}}}}},
                                    {"Owner", {"Owner", {}, {}}}}});
    auto first = d.root().child("Owner"), second = d.root().child("Owner", 1), part = first.child("Part");
    check(part.text("Name") == u"Default");
    rejects<ReferenceError>([&] { first.set("Chosen", part); });
    check(!first.target("Chosen") && part.incoming().empty());
    second.set("Chosen", part);
    rejects<ReferenceError>([&] { part.move_to(second, "Part"); });
    check(part.parent() == first && second.target("Chosen") == part && part.text("Name") == u"Default");
    d.validate();
}
void validate_paired_links(const ValidationView& view, const Record&, const Record& target) {
    if (view.incoming(target).size() != 2) throw ReferenceError("this choice requires two users");
}
void complete_incoming_preview() {
    const auto shared = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Node", {"Node"}, 0, std::nullopt}}},
        {"Node", {}, {{"Child", {"Node"}, 0, std::nullopt}}, {{"Next", {"Node"}, {}, false, {}, validate_paired_links}},
            {{"ParentNext", Calculation::ancestor_property, "Node", "Next", 0, Null{}}}}});
    Document d(shared, {"Root", {}, {{"Node", {"Node", {}, {{"Child", {"Node", {}, {}}}}}},
                                    {"Node", {"Node", {}, {}}}, {"Node", {"Node", {}, {}}}}});
    auto owner = d.root().child("Node"), child = owner.child("Child");
    auto first = d.root().child("Node", 1), second = d.root().child("Node", 2);
    child.update({{"Next", first}, {"ParentNext", first}});
    check(first.incoming().size() == 2 && owner.target("Next") == first && child.target("Next") == first);
    rejects<ReferenceError>([&] { child.update({{"Next", second}, {"ParentNext", first}}); });
    check(first.incoming().size() == 2 && second.incoming().empty() && child.target("Next") == first);
    child.update({{"ParentNext", second}, {"Next", second}});
    check(second.incoming().size() == 2 && first.incoming().empty());
    d.validate();
}
}

int main() {
    try {
        forwarding_and_atomicity(); selections_and_identity(); detach_move_copy(); same_pool_routing(); cycles_after_reparenting();
        complete_incoming_preview();
        std::cout << checks << " owner property checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
