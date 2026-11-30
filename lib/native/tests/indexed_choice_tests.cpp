#include <diptrace/detail/assembly.hpp>

#include <algorithm>
#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("indexed choice check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool caught = false;
    try { action(); } catch (const Exception&) { caught = true; }
    check(caught);
}
std::shared_ptr<const Schema> schema() {
    ReferenceDefinition choice{"UserField", {"UserField"}, "Component", false,
        SelectionScope{false, "Component", {}, {"UserFields"}, "UserField"}};
    choice.indexed = IndexedChoice{"FontType", 20, 0, true, NamedValue{"Type", std::int64_t{10}}};
    return std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Component", {"Component"}, 0, std::nullopt}}},
        {"Component", {{"Name", FieldKind::text, true}}, {{"UserFields", {"UserFields"}, 1, 1}, {"Shapes", {"Shapes"}, 1, 1}}},
        {"UserFields", {}, {{"UserField", {"UserField"}, 0, std::nullopt}}},
        {"UserField", {{"Name", FieldKind::text, true}, {"Value", FieldKind::text, true}}, {}},
        {"Shapes", {}, {{"Shape", {"Shape"}, 0, std::nullopt}}},
        {"Shape", {{"Type", FieldKind::integer, true}, {"Text", FieldKind::text, true}}, {}, {std::move(choice)}}});
}
RecordInit shape(std::int64_t type = 10, std::optional<std::int64_t> code = 21) {
    RecordInit result{"Shape", {{"Type", type}, {"Text", u"Authored template"}}, {}};
    if (code) result.values.push_back({"FontType", *code});
    return result;
}
RecordInit component() {
    return {"Component", {{"Name", u"Example"}}, {
        {"UserFields", {"UserFields", {}, {
            {"UserField", {"UserField", {{"Name", u"First"}, {"Value", u"A"}}, {}}},
            {"UserField", {"UserField", {{"Name", u"Second"}, {"Value", u"B"}}, {}}}}}},
        {"Shapes", {"Shapes", {}, {{"Shape", shape()}}}}}};
}
struct Example {
    Document document{schema(), {"Root", {}, {{"Component", component()}, {"Component", component()}}}};
    Record owner = document.root().child("Component"), other = document.root().child("Component", 1);
    Record fields = owner.child("UserFields"), shapes = owner.child("Shapes"), text = shapes.child("Shape");
    Record first = fields.child("UserField"), second = fields.child("UserField", 1);
};

void identity_and_views() {
    Example e;
    check(e.text.target("UserField") == e.second && e.text.integer("FontType") == 21 && e.second.incoming().size() == 1);
    e.second.move_to(e.fields, "UserField", 0);
    e.second.update({{"Name", u"Renamed"}, {"Value", u"Changed"}});
    check(e.text.integer("FontType") == 20 && e.text.target("UserField") == e.second);
    e.text.set("UserField", e.first);
    check(e.text.integer("FontType") == 21 && e.first.incoming().size() == 1 && e.second.incoming().empty());
    check(e.text.text("Text") == u"Authored template");
    rejects<ReferenceError>([&] { e.first.detach(); });
    auto copy = e.text.copy_to(e.shapes, "Shape");
    check(copy.target("UserField") == e.first && e.first.incoming().size() == 2);
    auto whole = e.owner.copy_to(e.document.root(), "Component");
    check(whole.child("Shapes").child("Shape").target("UserField") == whole.child("UserFields").child("UserField", 1));
    auto clone = e.document.clone();
    check(clone.root().child("Component").child("Shapes").child("Shape").target("UserField")
        == clone.root().child("Component").child("UserFields").child("UserField", 1));
    e.document.validate(); clone.validate();
}
void absence_and_scalar_edits() {
    Example e;
    auto missing = e.document.create(shape(10, {}));
    e.shapes.append("Shape", missing);
    check(!missing.has("FontType") && missing.has("UserField") && !missing.target("UserField"));
    check(missing.get("FontType", std::int64_t{7}) == Value{std::int64_t{7}});
    const auto names = missing.field_names();
    check(std::find(names.begin(), names.end(), "UserField") != names.end() && std::find(names.begin(), names.end(), "FontType") == names.end());
    missing.set("UserField", Null{});
    check(!missing.has("FontType"));
    rejects<ReferenceError>([&] { missing.set("UserField", e.other.child("UserFields").child("UserField")); });
    check(!missing.has("FontType") && !missing.target("UserField"));
    missing.set("UserField", e.first);
    check(missing.integer("FontType") == 20 && missing.target("UserField") == e.first);
    missing.remove("FontType");
    check(!missing.has("FontType") && !missing.target("UserField") && e.first.incoming().empty());
    rejects<std::out_of_range>([&] { missing.remove("FontType"); });
    missing.set("FontType", std::int64_t{1}); missing.set("UserField", Null{});
    check(missing.integer("FontType") == 1 && !missing.target("UserField"));
    missing.set("FontType", 21.0);
    check(missing.target("UserField") == e.second);
    // The native scalar setter coordinates the identity change too.
    missing.set("FontType", std::int64_t{0});
    check(!missing.target("UserField") && missing.integer("FontType") == 0);
    rejects<std::invalid_argument>([&] { missing.set("FontType", true); });
    rejects<std::invalid_argument>([&] { missing.set("FontType", 20.5); });
    rejects<std::invalid_argument>([&] { missing.update({{"UserField", Null{}}, {"FontType", std::int64_t{20}}}); });
    check(missing.integer("FontType") == 0);
    rejects<ReferenceError>([&] { missing.set("UserField", std::int64_t{20}); });
    e.document.validate();
}
void activation_and_atomicity() {
    Example e;
    auto drawing = e.document.create(shape(1, 21));
    e.shapes.append("Shape", drawing);
    check(drawing.integer("FontType") == 21 && !drawing.target("UserField"));
    auto literal_copy = drawing.copy_to(e.shapes, "Shape");
    check(literal_copy.integer("FontType") == 21 && !literal_copy.target("UserField"));
    literal_copy.set("UserField", Null{});
    check(literal_copy.integer("FontType") == 0 && !literal_copy.target("UserField"));
    drawing.set("Type", std::int64_t{10});
    check(drawing.target("UserField") == e.second && e.second.incoming().size() == 2);
    rejects<ReferenceError>([&] { drawing.update({{"Type", std::int64_t{1}}, {"Text", u"Invalid"}}); });
    check(drawing.integer("Type") == 10 && drawing.text("Text") == u"Authored template");
    drawing.update({{"Type", std::int64_t{1}}, {"FontType", std::int64_t{0}}});
    check(drawing.integer("Type") == 1 && drawing.integer("FontType") == 0 && !drawing.target("UserField"));
    auto pending = e.document.create(shape(10, 20));
    check(pending.integer("FontType") == 20 && !pending.target("UserField"));
    e.shapes.append("Shape", pending);
    check(pending.target("UserField") == e.first && pending.integer("FontType") == 20);
    auto detached = e.document.create(shape(10, 21));
    auto attached_copy = detached.copy_to(e.shapes, "Shape");
    check(attached_copy.target("UserField") == e.second && !detached.target("UserField"));
    rejects<ReferenceError>([&] { pending.move_to(e.other.child("Shapes"), "Shape"); });
    check(pending.parent() == e.shapes && pending.target("UserField") == e.first);
    e.document.validate();
}
void unavailable_and_scope() {
    Example e;
    auto drawing = e.document.create(shape(10, 42));
    e.shapes.append("Shape", drawing);
    check(drawing.integer("FontType") == 42 && std::holds_alternative<UnresolvedReference>(drawing.get("UserField")));
    rejects<ReferenceError>([&] { (void)drawing.target("UserField"); });
    auto extra = e.document.create({"UserField", {{"Name", u"Extra"}, {"Value", u"E"}}, {}});
    rejects<ReferenceError>([&] { e.fields.append("UserField", extra); });
    rejects<ReferenceError>([&] { drawing.set("Type", std::int64_t{1}); });
    rejects<ReferenceError>([&] { drawing.move_to(e.other.child("Shapes"), "Shape"); });
    check(drawing.integer("FontType") == 42 && drawing.parent() == e.shapes);
    auto copied = drawing.copy_to(e.shapes, "Shape");
    check(copied.integer("FontType") == 42);
    drawing.set("UserField", Null{}); copied.remove("FontType");
    check(drawing.integer("FontType") == 0 && !copied.has("FontType"));
    e.fields.append("UserField", extra);
    rejects<ReferenceError>([&] { drawing.set("UserField", UnresolvedReference{{{"Index", std::int64_t{1}}}}); });
    e.document.validate();
}
void bulk_input() {
    detail::Assembler builder(schema());
    std::vector<detail::FieldValue> values;
    const auto root = builder.append(builder.type("Root"), values);
    const auto owner_type = builder.type("Component"); values = {{builder.field(owner_type, "Name"), u"Imported"}};
    const auto owner = builder.append(owner_type, values, root, "Component");
    values.clear(); const auto shapes = builder.append(builder.type("Shapes"), values, owner, "Shapes");
    const auto type = builder.type("Shape");
    values = {{builder.field(type, "Type"), std::int64_t{10}}, {builder.field(type, "Text"), u"Unchanged"},
              {builder.field(type, "UserField"), std::int64_t{20}}};
    const auto source = builder.append(type, values, shapes, "Shape");
    check(builder.get(source, builder.field(type, "UserField")) == Value{std::int64_t{20}});
    // Resources may follow their consumers. Only finish publishes the model.
    values.clear(); const auto fields = builder.append(builder.type("UserFields"), values, owner, "UserFields");
    const auto field_type = builder.type("UserField");
    values = {{builder.field(field_type, "Name"), u"Data"}, {builder.field(field_type, "Value"), u"Value"}};
    (void)builder.append(field_type, values, fields, "UserField");
    auto document = builder.finish(); auto component = document.root().child("Component");
    auto text = component.child("Shapes").child("Shape");
    check(text.integer("FontType") == 20 && text.target("UserField") == component.child("UserFields").child("UserField"));
    check(text.text("Text") == u"Unchanged");
    document.validate();
}
}
int main() {
    try {
        identity_and_views(); absence_and_scalar_edits(); activation_and_atomicity(); unavailable_and_scope(); bulk_input();
        std::cout << checks << " indexed choice checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
