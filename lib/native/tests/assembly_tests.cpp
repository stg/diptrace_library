#include <diptrace/asc.hpp>
#include <diptrace/detail/assembly.hpp>

#include <iostream>

namespace {
using namespace diptrace;
using namespace diptrace::detail;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("assembly check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Exception&) { rejected = true; }
    check(rejected);
}

std::shared_ptr<const Schema> catalogue() {
    return std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Group", {"Group"}, 1, std::nullopt}}},
        {"Group", {{"Name", FieldKind::text, true}}, {{"Item", {"Item"}, 1, std::nullopt}}},
        {"Item", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}, {"Text", FieldKind::text}}, {},
            {{"Next", {"Item"}, "Group"}, {"Required", {"Item"}, "Group", true}},
            {{"Name", Calculation::reference_property, "Next", "Text", 0, u"missing"},
             {"Index", Calculation::ordinal, {}, {}, 0, Null{}}}},
    });
}

void links_and_current_edits() {
    const auto schema = catalogue();
    Assembler builder(schema);
    const auto root_type = builder.type("Root"), group_type = builder.type("Group"), item_type = builder.type("Item");
    std::vector<FieldValue> values;
    const auto root = builder.append(root_type, values);
    values = {{builder.field(group_type, "Name"), std::u16string(200, u'g')}};
    const auto group = builder.append(group_type, values, root, "Group");
    const auto x = builder.field(item_type, "X"), y = builder.field(item_type, "Y"),
        text = builder.field(item_type, "Text"), required = builder.field(item_type, "Required");
    check(builder.definition(item_type, x).name == "X" && builder.definition(item_type, x).kind == FieldKind::number);
    rejects<std::invalid_argument>([&] { (void)builder.definition(group_type, x); });
    values = {{x, 1.25}, {y, -2.}, {text, u"a"}, {required, UnresolvedReference{{{"Index", std::int64_t{1}}}}}};
    const auto a = builder.append(item_type, values, group, "Item");
    values = {{x, 3.}, {y, 4.}, {text, u"b"}, {required, UnresolvedReference{{{"Index", std::int64_t{0}}}}}};
    const auto b = builder.append(item_type, values, group, "Item");
    builder.resolve(a, "Next", b); builder.resolve(a, "Required", b); builder.resolve(b, "Required", a);
    check(std::get<double>(builder.get(a, x)) == 1.25 && builder.has(a, y));
    check(builder.children(group, "Item").size() == 2);
    values = {{x, 7.5}, {text, u"updated"}};
    builder.update(a, values);
    rejects<ReferenceError>([&] { (void)builder.get(a, required); });
    check(builder.target_ordinal(a, required) == 1);
    (void)builder.copy_subtree(group, root, "Group");
    auto document = builder.finish(); document.validate();
    check(document.root().kind().empty() && document.root().type() == "Root");
    auto owner = document.root().child("Group"), first = owner.child("Item", 0), second = owner.child("Item", 1);
    check(first.target("Next") == second && first.target("Required") == second && second.target("Required") == first);
    check(!second.target("Next") && first.number("X") == 7.5 && first.text("Text") == u"updated" && first.text("Name") == u"b");
    check(second.incoming().size() == 2 && first.incoming().size() == 1);
    const auto copied = document.root().child("Group", 1);
    const auto copied_first = copied.child("Item", 0), copied_second = copied.child("Item", 1);
    check(copied_first.target("Required") == copied_second && copied_second.target("Required") == copied_first
        && copied_first.target("Next") == copied_second && copied_first.text("Text") == u"updated");
    second.set("Text", u"renamed"); check(first.text("Name") == u"renamed");
    second.move_to(owner, "Item", 0); check(first.integer("Index") == 1 && second.integer("Index") == 0);
    document.validate();
    auto clone = document.clone(); clone.validate();
    check(clone.root().child("Group").child("Item", 1).target("Next") == clone.root().child("Group").child("Item", 0));
    rejects<std::logic_error>([&] { (void)builder.finish(); });
    rejects<std::logic_error>([&] { (void)builder.type("Root"); });
    rejects<std::logic_error>([&] { (void)builder.get(a, x); });
}

void rejects_unpublishable_designs() {
    const auto schema = catalogue();
    {
        Assembler builder(schema); rejects<std::invalid_argument>([&] { (void)builder.finish(); });
        rejects<std::logic_error>([&] { (void)builder.type("Root"); });
    }
    {
        Assembler builder(schema); std::vector<FieldValue> fields;
        (void)builder.append(builder.type("Root"), fields);
        rejects<std::invalid_argument>([&] { (void)builder.finish(); });
    }
    {
        Assembler a(schema), b(schema); std::vector<FieldValue> fields;
        const auto foreign = a.append(a.type("Root"), fields);
        rejects<std::out_of_range>([&] { (void)b.append(b.type("Group"), fields, foreign, "Group"); });
        rejects<std::logic_error>([&] { (void)b.finish(); });
    }
    {
        Assembler a(schema), b(catalogue()); std::vector<FieldValue> fields;
        const auto foreign = a.type("Root");
        rejects<std::invalid_argument>([&] { (void)b.append(foreign, fields); });
    }
    {
        Assembler builder(schema); std::vector<FieldValue> fields;
        const auto root = builder.append(builder.type("Root"), fields);
        const auto group_type = builder.type("Group");
        fields = {{builder.field(group_type, "Name"), u"one"}};
        const auto first = builder.append(group_type, fields, root, "Group");
        fields = {{builder.field(group_type, "Name"), u"two"}};
        const auto second = builder.append(group_type, fields, root, "Group");
        const auto item_type = builder.type("Item");
        const auto data = [&] { return std::vector<FieldValue>{{builder.field(item_type, "X"), 1.},
            {builder.field(item_type, "Y"), 2.}, {builder.field(item_type, "Required"), UnresolvedReference{{{"Key", u"unknown"}}}}}; };
        fields = data(); const auto a = builder.append(item_type, fields, first, "Item");
        fields = data(); const auto b = builder.append(item_type, fields, second, "Item");
        rejects<ReferenceError>([&] { builder.resolve(a, "Next", b); });
        rejects<std::logic_error>([&] { (void)builder.finish(); });
    }
    {
        Assembler builder(schema); std::vector<FieldValue> fields;
        const auto root = builder.append(builder.type("Root"), fields);
        const auto group_type = builder.type("Group");
        fields = {{builder.field(group_type, "Name"), u"one"}};
        const auto group = builder.append(group_type, fields, root, "Group");
        const auto item_type = builder.type("Item");
        fields = {{builder.field(item_type, "X"), 1.}, {builder.field(item_type, "Y"), 2.}};
        rejects<std::invalid_argument>([&] { (void)builder.append(item_type, fields, group, "Item"); });
    }
}

void direct_stream_to_model() {
    // Synthetic geometry grammar proves cursor -> final rows -> editable model
    // -> direct output, without pretending to be a complete family adapter.
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Geometry", {}, {{"Point", {"Point"}, 0, std::nullopt}}},
        {"Point", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}}, {}},
    });
    asc::Writer input; input.begin(u"Geometry");
    constexpr unsigned population = 10'001;
    for (unsigned i = 0; i < population; ++i) {
        input.begin(u"Point"); input.number(i * .125); input.number(i * -.25); input.end();
    }
    input.end();
    const auto read = [&](const std::u16string& text) {
        asc::Reader reader(text); reader.begin(u"Geometry");
        Assembler builder(schema); std::vector<FieldValue> values;
        const auto root = builder.append(builder.type("Geometry"), values);
        const auto point = builder.type("Point");
        const auto x = builder.field(point, "X"), y = builder.field(point, "Y");
        while (reader.peek().kind == asc::Kind::open) {
            reader.begin(u"Point"); values.clear();
            values.push_back({x, reader.number().value}); values.push_back({y, reader.number().value});
            (void)builder.append(point, values, root, "Point"); reader.end();
        }
        reader.end(); reader.finish(); return builder.finish();
    };
    auto document = read(input.finish()); document.validate();
    check(document.memory().records == population + 1 && document.root().child_count() == population);
    auto point = document.root().child("Point", 5000); point.set("X", 42.125); point.set("Y", -42.25);
    asc::Writer output; output.begin(u"Geometry");
    for (const auto& item : document.root().children("Point")) {
        output.begin(u"Point"); output.number(item.number("X")); output.number(item.number("Y")); output.end();
    }
    output.end();
    auto restored = read(output.finish()); restored.validate();
    for (unsigned i = 0; i < population; ++i) {
        const auto item = restored.root().child("Point", i);
        check(item.number("X") == (i == 5000 ? 42.125 : i * .125));
        check(item.number("Y") == (i == 5000 ? -42.25 : i * -.25));
    }
}
}
int main() {
    try {
        links_and_current_edits(); rejects_unpublishable_designs(); direct_stream_to_model();
        std::cout << checks << " assembly checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
