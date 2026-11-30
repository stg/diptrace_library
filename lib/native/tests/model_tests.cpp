#include <diptrace/model.hpp>

#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

using namespace diptrace;

namespace {
std::size_t checks = 0;
void check(bool condition, const char* message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
template<class Error, class Action> void rejects(Action action, const char* message) {
    ++checks;
    try { action(); }
    catch (const Error&) { return; }
    throw std::runtime_error(message);
}
std::shared_ptr<const Schema> schema() {
    return std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {{"Name", FieldKind::text, true}}, {{"Group", {"Group"}, 0, std::nullopt}, {"Required", {"Group"}, 1, 1}}},
        {"Group", {{"Name", FieldKind::text, true}}, {{"Item", {"Point", "Group"}, 0, std::nullopt}}},
        {"Point", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}, {"Note", FieldKind::text, false, true}}, {}},
    });
}
RecordInit point(double x) { return {"Point", {{"X", x}, {"Y", -x}}, {}}; }
RecordInit group(std::u16string name) { return {"Group", {{"Name", std::move(name)}}, {}}; }
RecordInit initial() {
    auto first = group(u"first");
    first.children = {{"Item", point(1)}, {"Item", point(2)}, {"Item", point(3)}};
    return {"Root", {{"Name", u"Example"}}, {
        {"Required", group(u"required")},
        {"Group", std::move(first)},
        {"Group", group(u"second")}}};
}

void fields_and_ownership() {
    const auto declarations = schema();
    check(declarations->record_types() == std::vector<std::string_view>{"Root", "Group", "Point"},
        "the compiled catalogue lists types in declaration order");
    const auto declared_fields = declarations->field_definitions("Point");
    check(declared_fields.size() == 3 && declared_fields[2].name == "Note" && declared_fields[2].nullable,
        "the catalogue describes optional fields before any record exists");
    const auto children = declarations->child_definitions("Group");
    check(children.size() == 1 && children[0].name == "Item" && children[0].minimum == 0
        && !children[0].maximum && children[0].types == std::vector<std::string>{"Point", "Group"},
        "catalogue children expose multiplicity and all permitted types");
    check(declarations->reference_targets("Point", "X").empty(), "a scalar field has no reference targets");
    Document document(declarations, initial());
    document.validate();
    auto root = document.root();
    auto first = root.child("Group", 0), second = root.child("Group", 1);
    auto a = first.child("Item", 0), b = first.child("Item", 1), c = first.child("Item", 2);
    check(root.kind().empty() && root.type() == "Root", "document root has no child tag");
    check(a.kind() == "Item" && a.type() == "Point", "owned tag differs from record type");
    check(a.parent() == first, "parent view resolves the current owner");
    check(root.child_count() == 3 && root.child_count("Group") == 2, "mixed child kinds preserve counts");
    check(std::get<std::u16string>(root.get("Name")) == u"Example", "named reflection returns owned text");
    check(std::get<double>(a.get("unknown", 5.0)) == 5, "unknown lookup accepts explicit fallback");
    check(std::get<bool>(a.get("Note", false)) == false, "absent field accepts fallback");
    check(a.field_names() == std::vector<std::string_view>{"X", "Y"}, "reflection omits absent optional fields");
    check(a.field_names(true) == std::vector<std::string_view>{"X", "Y", "Note"}, "reflection can describe absent field names");
    a.set("Note", Null{});
    check(a.field_names() == a.field_names(true), "present null remains visible in reflection");
    check(std::holds_alternative<Null>(a.get("Note", 5.0)), "present null does not use fallback");
    a.remove("Note");
    check(!a.has("Note"), "optional field removal updates presence");
    rejects<std::out_of_range>([&] { (void)a.get("Note"); }, "absent required lookup throws");
    rejects<std::invalid_argument>([&] { a.remove("X"); }, "required field removal rejected");
    rejects<std::invalid_argument>([&] { a.update({{"X", 8.0}, {"Y", u"bad"}}); }, "invalid update rejected");
    check(a.number("X") == 1 && a.number("Y") == -1, "failed update is atomic");
    a.update({{"X", 1.5}, {"Y", -1.5}});
    check(a.number("X") == 1.5 && a.number("Y") == -1.5, "valid group update commits");
    c.move_to(first, "Item", 0);
    check(first.child("Item", 0) == c && first.child("Item", 1) == a && first.child("Item", 2) == b,
        "same-parent move uses resulting ordinal");
    c.move_to(first, "Item", 2);
    check(first.child("Item", 2) == c, "same-parent move can append after removal");
    rejects<std::out_of_range>([&] { c.move_to(second, "Item", 1); }, "invalid target ordinal rejected");
    check(c.parent() == first && second.child_count() == 0, "invalid move leaves both parents unchanged");
    second.append("Item", c);
    check(c.parent() == second && first.child_count("Item") == 2, "move updates both ownership views");
    rejects<std::invalid_argument>([&] { first.move_to(c, "Item"); }, "leaf cannot own children");
    auto nested = document.create(group(u"nested"));
    first.append("Item", nested);
    rejects<std::invalid_argument>([&] { first.move_to(nested, "Item"); }, "ownership cycle rejected");
    check(first.parent() == root && nested.parent() == first, "cycle rejection is atomic");
    rejects<std::invalid_argument>([&] { root.child("Required").detach(); }, "minimum child count enforced");
    rejects<std::invalid_argument>([&] { root.append("Required", second); }, "maximum child count enforced");
    check(root.child_count("Group") == 2, "maximum rejection retains old owner");
    rejects<std::invalid_argument>([&] { root.detach(); }, "root cannot be detached");
    Document foreign(declarations, initial());
    rejects<std::out_of_range>([&] { first.append("Item", foreign.root().child("Group").child("Item")); }, "foreign ownership rejected");
    auto detached = first.child("Item");
    detached.detach();
    check(!detached.parent() && detached.kind() == "Item", "detached view owns its current data/tag");
    detached.set("X", 9.0);
    first.append("Item", detached);
    check(first.child("Item", first.child_count("Item") - 1) == detached && detached.number("X") == 9,
        "detached edit and reattachment preserve identity");
    document.validate();
}

void lifetime_and_clone() {
    Document document(schema(), initial());
    auto first = document.root().child("Group");
    const auto before = document.memory().records;
    auto copy = first.clone();
    check(!copy.parent() && copy.kind() == first.kind(), "clone is detached and retains tag");
    check(copy != first && copy.child("Item") != first.child("Item"), "clone has independent identities");
    copy.child("Item").set("X", 17.0);
    check(first.child("Item").number("X") == 1, "clone fields are independent");
    auto retained = copy.child("Item", 1);
    copy = {};
    check(retained.valid() && retained.parent().has_value() && retained.number("X") == 2,
        "retained descendant keeps its ownership tree alive");
    check(document.memory().records == before + 4, "detached tree remains intact while a descendant has a view");
    retained = {};
    check(document.memory().records == before, "last detached view releases its data");
    auto dead = first.child("Item");
    auto dead_copy = dead;
    dead.erase();
    check(!dead.valid() && !dead_copy.valid(), "explicit erase invalidates all views of that record");
    auto replacement = document.create(point(99));
    first.append("Item", replacement);
    check(dead != replacement && !dead.valid(), "slot reuse never aliases a retained view");
    rejects<std::out_of_range>([&] { (void)dead.number("X"); }, "deleted view rejects access");
    dead_copy = dead;
    check(!dead_copy.valid(), "copying a stale token does not revive it");
    auto subtree = first.clone();
    auto child = subtree.child("Item");
    subtree.erase();
    check(!child.valid() && !subtree.valid(), "explicit subtree erase invalidates descendants");
    auto moved = std::move(document);
    check(first.valid() && first.child_count() == 3, "document move keeps record views alive");
    rejects<std::out_of_range>([&] { (void)document.root(); }, "moved document rejects root access");
    moved.validate();
    Record survivor;
    {
        Document temporary(schema(), initial());
        survivor = temporary.root().child("Group").child("Item");
    }
    check(survivor.number("X") == 1 && survivor.parent().has_value(), "record view retains its store after wrapper destruction");
    rejects<std::out_of_range>([] { (void)Record{}.get("X"); }, "empty view rejects access");
    const Value text = u"literal";
    check(std::get<std::u16string>(text) == u"literal", "text literal never silently becomes boolean");
    Value text_copy = text;
    text_copy = Value{u"other"};
    check(std::get<std::u16string>(text) == u"literal", "boundary values own independent text");
}

void rejected_construction() {
    Document document(schema(), initial());
    const auto population = document.memory().records;
    auto group_view = document.root().child("Group");
    RecordInit bad{"Group", {{"Name", u"new"}}, {{"Item", point(4)}, {"Item", {"Point", {{"X", 5.0}}, {}}}}};
    rejects<std::invalid_argument>([&] { (void)document.create(bad); }, "late missing scalar rejects whole subtree");
    check(document.memory().records == population && group_view.child("Item").number("X") == 1,
        "failed subtree build rolls back all new rows and keeps existing identities");
    auto missing = initial();
    missing.children.erase(missing.children.begin());
    rejects<std::invalid_argument>([&] { Document invalid(schema(), missing); }, "initialization must supply required children");
    rejects<std::invalid_argument>([] {
        Schema invalid({{"A", {}, {{"B", {"undeclared"}, 0, 1}}}});
    }, "schema rejects unknown owned type");
    rejects<std::invalid_argument>([] {
        Schema invalid({{"A", {{"B", FieldKind::text}}, {{"B", {"A"}, 0, 1}}}});
    }, "schema rejects field/child name collision");
    document.validate();
}

void randomized_order() {
    Document document(schema(), initial());
    auto root = document.root();
    auto left = root.child("Group", 0), right = root.child("Group", 1);
    auto left_expected = left.children("Item"), right_expected = right.children("Item");
    for (int i = 4; i != 80; ++i) {
        auto value = document.create(point(i));
        left.append("Item", value); left_expected.push_back(value);
    }
    std::mt19937 random(0x1843);
    for (int i = 0; i != 4000; ++i) {
        const bool from_left = (random() & 1u) != 0;
        auto& source = from_left ? left_expected : right_expected;
        if (source.empty()) continue;
        const auto index = random() % source.size();
        auto value = source[index];
        source.erase(source.begin() + static_cast<std::ptrdiff_t>(index));
        const bool to_left = (random() & 1u) != 0;
        auto& target = to_left ? left_expected : right_expected;
        const auto position = random() % (target.size() + 1);
        value.move_to(to_left ? left : right, "Item", position);
        target.insert(target.begin() + static_cast<std::ptrdiff_t>(position), value);
        check(left.children("Item") == left_expected && right.children("Item") == right_expected,
            "random movement matches independent sequence oracle");
        for (const auto& sequence : {&left_expected, &right_expected})
            for (std::size_t i = 0; i != sequence->size(); ++i)
                check((*sequence)[i].ordinal() == i, "sibling ordinal follows random moves");
    }
    document.validate();
}

void mixed_kind_ordinals() {
    auto declarations = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"A", {"Point"}, 0, std::nullopt}, {"B", {"Point"}, 0, std::nullopt}}},
        {"Point", {}, {}},
    });
    const RecordInit row{"Point", {}, {}};
    Document document(declarations, {"Root", {}, {{"A", row}, {"B", row}, {"A", row}, {"B", row}}});
    auto root = document.root();
    auto first_a = root.child("A"), second_a = root.child("A", 1);
    auto first_b = root.child("B"), second_b = root.child("B", 1);
    check(second_a.path() == "/A[2]" && second_b.path() == "/B[2]", "interleaved kinds have independent ordinals");
    first_a.move_to(root, "B", 1);
    check(second_a.path() == "/A[1]" && first_a.path() == "/B[2]" && second_b.path() == "/B[3]",
        "retagging updates only the affected kinds");
    first_a.detach();
    check(first_a.path() == "/" && first_a.ordinal() == 0 && second_b.ordinal() == 1,
        "detaching clears the position and closes the gap");
    first_b.erase();
    auto reused = root.add("A", row, 0);
    check(second_b.ordinal() == 0 && reused.ordinal() == 0 && second_a.ordinal() == 1,
        "erasing and reusing a slot assign current positions");
    auto copy = document.clone();
    check(copy.root().child("A", 1).path() == second_a.path() && copy.root().child("B").path() == second_b.path(),
        "cloning rebuilds sibling ordinals from copied ownership");
    document.validate();
}

void lazy_walk() {
    Document document(schema(), initial());
    auto root = document.root();
    auto group = root.child("Group");
    auto first = group.child("Item");
    auto walk = root.walk(true);
    check(walk.next() == root && walk.next() == root.child("Required") && walk.next() == group,
        "walk begins in depth-first ownership order");
    first.set("X", 4.0);
    rejects<std::invalid_argument>([&] { root.child("Required").detach(); }, "failed edit leaves walk usable");
    for (std::size_t index = 0; index < 3; ++index)
        check(walk.next() == group.child("Item", index), "walk descends before visiting a sibling");
    check(walk.next() == root.child("Group", 1) && !walk.next(), "walk reaches the end of the tree");
    auto interrupted = group.walk();
    check(interrupted.next() == first, "walk skips its starting record by default");
    first.detach();
    rejects<std::logic_error>([&] { (void)interrupted.next(); }, "structural edits invalidate an unfinished walk");
    check(!walk.next(), "an exhausted walk stays exhausted after a structural edit");
    auto retained = [] { return Document(schema(), initial()).root().walk(); }();
    check(retained.next()->kind() == "Required", "walk holds the ownership tree alive");
}

void dense_geometry() {
    Document document(schema(), initial());
    auto group = document.root().child("Group");
    auto first = group.child("Item");
    for (int i = 0; i != 10000; ++i) group.append("Item", document.create(point(i)));
    check(first.number("X") == 1 && first.parent() == group, "large growth retains native views");
    const auto memory = document.memory();
    check(memory.records == 10007 && memory.identity_capacity_bytes + memory.value_capacity_bytes
        + memory.child_capacity_bytes < 90 * memory.records, "ownership uses bounded dense storage");
    std::cout << "10007-record owned geometry capacity bytes: "
              << memory.identity_capacity_bytes + memory.value_capacity_bytes + memory.child_capacity_bytes << '\n';
    document.validate();
}
}

int main() {
    try {
        fields_and_ownership(); lifetime_and_clone(); rejected_construction(); randomized_order(); mixed_kind_ordinals();
        lazy_walk(); dense_geometry();
        std::cout << checks << " model checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "model check failed: " << error.what() << '\n';
        return 1;
    }
}
