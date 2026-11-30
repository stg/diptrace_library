#include <diptrace/detail/assembly.hpp>
#include <diptrace/geometry.hpp>
#include <diptrace/validation.hpp>

#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("domain check failed: " + std::to_string(checks));
}
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Error&) { rejected = true; }
    check(rejected);
}

Value center(const Record& group, const ComputedField& field) {
    std::optional<geometry::Bounds> envelope;
    for (const auto& use : group.incoming()) if (use.name == "Group") {
        geometry::Pad pad;
        pad.position = {use.source.number("X"), use.source.number("Y")};
        pad.width = use.source.number("Width"); pad.height = use.source.number("Height");
        const auto bounds = geometry::pad_bounds(pad);
        if (bounds) envelope = envelope ? envelope->united(*bounds) : bounds;
    }
    const auto point = envelope ? envelope->center() : geometry::Point{0, 0};
    return field.name == "X" ? point.x : point.y;
}
Value cycle(const Record& record, const ComputedField&) { return record.get("Cycle"); }
Value forbidden_calculation(const Record& record, const ComputedField&) {
    auto writable = record; writable.set("Enabled", false); return 0.;
}
void pad_values(const ValidationView& view, const Record& pad) {
    if (view.number(pad, "Width") < 0 || view.number(pad, "Height") < 0)
        throw std::invalid_argument("negative physical dimensions");
    if (view.has(pad, "RequiredOption") && !view.has(pad, "Option"))
        throw std::invalid_argument("option is required while its requirement is present");
    if (view.has(pad, "Mode") && view.integer(pad, "Mode") != 2)
        throw std::invalid_argument("only test mode two is enabled");
}
void group_link(const ValidationView& view, const Record& source, const Record& target) {
    if (!view.boolean(target, "Enabled") || view.kind(target) != "Group") throw ReferenceError("group is disabled or misplaced");
    if (view.incoming(target).size() > 2) throw ReferenceError("group is full");
    if (view.target(source, "Group") != target) throw ReferenceError("validator did not see the complete proposed link");
}
void order(const ValidationView& view, const Record& root) {
    if (!view.boolean(root, "Locked")) return;
    const auto groups = view.children(root, "Group");
    if (groups.empty() || std::get<std::u16string>(view.get(groups.front(), "Name")) != u"A")
        throw std::invalid_argument("first group is locked");
}
std::shared_ptr<const Schema> schema() {
    RecordDefinition root{"Root", {{"Locked", FieldKind::boolean, true}}, {
        {"Group", {"Group"}, 0, std::nullopt}, {"Other", {"Group"}, 0, std::nullopt}, {"Pad", {"Pad"}, 0, std::nullopt}}, {}, {}};
    root.validate = order;
    RecordDefinition group{"Group", {{"Name", FieldKind::text, true}, {"Enabled", FieldKind::boolean, true}}, {}, {}, {
        {"X", Calculation::function, {}, {}, 0, Null{}, center}, {"Y", Calculation::function, {}, {}, 0, Null{}, center},
        {"Cycle", Calculation::function, {}, {}, 0, Null{}, cycle},
        {"Forbidden", Calculation::function, {}, {}, 0, Null{}, forbidden_calculation}}};
    group.reference_inputs = {"Enabled"};
    RecordDefinition pad{"Pad", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true},
        {"Width", FieldKind::number, true}, {"Height", FieldKind::number, true},
        {"Option", FieldKind::text}, {"RequiredOption", FieldKind::boolean}, {"Mode", FieldKind::integer}}, {},
        {{"Group", {"Group"}, {}, false, {}, group_link}}, {}};
    pad.validate = pad_values;
    return std::make_shared<Schema>(std::vector<RecordDefinition>{std::move(root), std::move(group), std::move(pad)});
}
RecordInit pad(double x) { return {"Pad", {{"X", x}, {"Y", 0.}, {"Width", 2.}, {"Height", 2.}, {"Option", u"exists"}, {"RequiredOption", true}}, {}}; }
RecordInit initial() {
    return {"Root", {{"Locked", true}}, {
        {"Group", {"Group", {{"Name", u"A"}, {"Enabled", true}}, {}}},
        {"Group", {"Group", {{"Name", u"B"}, {"Enabled", true}}, {}}},
        {"Pad", pad(10)}, {"Pad", pad(14)}, {"Pad", pad(20)}}};
}

void fields_and_links() {
    Document document(schema(), initial());
    auto root = document.root(), a = root.child("Group", 0), b = root.child("Group", 1);
    auto first = root.child("Pad", 0), second = root.child("Pad", 1), third = root.child("Pad", 2);
    first.set("Group", a); second.set("Group", a);
    check(a.number("X") == 12 && a.number("Y") == 0 && b.number("X") == 0);
    first.set("X", 6.); check(a.number("X") == 10);
    rejects<ReferenceError>([&] { a.set("Enabled", false); });
    rejects<ReferenceError>([&] { third.set("Group", a); });
    check(a.boolean("Enabled") && !third.target("Group") && a.incoming().size() == 2);
    rejects<std::invalid_argument>([&] { first.update({{"X", 100.}, {"Width", -1.}}); });
    check(first.number("X") == 6 && first.number("Width") == 2);
    rejects<std::invalid_argument>([&] { first.remove("Option"); });
    check(first.text("Option") == u"exists");
    first.remove("RequiredOption"); first.remove("Option"); check(!first.has("Option"));
    first.set("Mode", 2.0); check(first.integer("Mode") == 2);
    rejects<std::invalid_argument>([&] { b.move_to(root, "Group", 0); });
    rejects<std::invalid_argument>([&] { a.erase(); });
    check(root.child("Group", 0) == a);
    root.set("Locked", false);
    rejects<ReferenceError>([&] { a.move_to(root, "Other"); });
    second.set("Group", b); first.remove("Group"); a.set("Enabled", false);
    check(a.number("X") == 0 && b.number("X") == 14); document.validate();
}

void calculation_guards() {
    Document document(schema(), initial()); auto group = document.root().child("Group");
    rejects<ReferenceError>([&] { (void)group.get("Cycle"); });
    rejects<std::logic_error>([&] { (void)group.get("Forbidden"); });
    check(group.boolean("Enabled") && group.number("X") == 0);
    group.set("Name", u"A"); document.validate();
    rejects<std::invalid_argument>([] { Schema invalid({{"A", {}, {}, {}, {{"Broken", Calculation::function}}}}); });
}

void construction_and_copy() {
    auto definitions = schema();
    Document document(definitions, initial());
    auto root = document.root(); root.set("Locked", false);
    auto a = root.child("Group"), first = root.child("Pad"); first.set("Group", a);
    auto copied = first.copy_to(root, "Pad");
    check(copied.target("Group") == a && a.incoming().size() == 2);
    const auto population = document.memory().records;
    rejects<ReferenceError>([&] { (void)first.copy_to(root, "Pad"); });
    check(document.memory().records == population && a.incoming().size() == 2);
    auto clone = document.clone(); clone.validate();
    check(clone.root().child("Group").incoming().size() == 2);
    document.validate();
    // A constructor callback must not let its temporary Record views reclaim
    // the not-yet-published root. Validation sees complete incoming indexes.
    rejects<std::invalid_argument>([&] { auto invalid = document.create(pad(-1)); invalid.set("Width", -1.); });
    check(document.memory().records == population);
    detail::Assembler builder(definitions); std::vector<detail::FieldValue> values;
    const auto type = builder.type("Root"); values = {{builder.field(type, "Locked"), true}};
    (void)builder.append(type, values);
    rejects<std::invalid_argument>([&] { (void)builder.finish(); });
}
}
int main() {
    try { fields_and_links(); calculation_guards(); construction_and_copy(); std::cout << checks << " domain checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
