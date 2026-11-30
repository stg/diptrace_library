#include <diptrace/model.hpp>
#include <diptrace/detail/record_pool.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace diptrace;
using diptrace::detail::RecordLayout;
using diptrace::detail::RecordPool;
using diptrace::detail::FieldValue;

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
FieldDefinition flags(std::string name, std::uint32_t count) {
    FieldDefinition field{std::move(name), FieldKind::tuple, true};
    field.item_kind = FieldKind::boolean;
    field.length = count;
    return field;
}

void packed_flags() {
    auto layout = std::make_shared<RecordLayout>("Verification", std::vector<FieldDefinition>{flags("Flags", 4)});
    check(layout->row_bytes() == 1, "four mandatory boolean tuple members occupy one byte");
    const auto field = layout->field("Flags");
    RecordPool pool(layout);
    const std::array values{FieldValue{field, Tuple{true, false, true, false}}};
    const auto record = pool.create(values);
    check(std::get<Tuple>(pool.get(record, field)) == Tuple({true, false, true, false}), "tuple value reads back in member order");
    for (int i = 0; i != 16; ++i) {
        const Tuple bits{bool(i & 1), bool(i & 2), bool(i & 4), bool(i & 8)};
        pool.set(record, field, bits);
        check(std::get<Tuple>(pool.get(record, field)) == bits, "every four-flag combination remains distinct");
    }
    rejects<std::invalid_argument>([&] { pool.set(record, field, Tuple{true, false}); }, "wrong tuple length rejected");
    rejects<std::invalid_argument>([&] { pool.set(record, field, Tuple{true, false, true, std::int64_t{1}}); }, "boolean tuple does not accept integer flags");
    for (int i = 0; i != 10000; ++i) (void)pool.create(values);
    const auto memory = pool.memory();
    check(memory.row_bytes == 1 && memory.text_capacity_bytes == 0 && memory.selector_capacity_bytes == 0,
        "stored flags have no per-row tuple vector, string or selector arena");
    std::cout << "10001 four-flag records value/identity capacity bytes: "
              << memory.value_capacity_bytes + memory.identity_capacity_bytes << '\n';

    auto empty = std::make_shared<RecordLayout>("Empty", std::vector<FieldDefinition>{flags("Flags", 0)});
    check(empty->row_bytes() == 0, "empty fixed tuple needs no payload");
    RecordPool rows(empty);
    const std::array none{FieldValue{empty->field("Flags"), Tuple{}}};
    const auto id = rows.create(none);
    check(std::get<Tuple>(rows.get(id, empty->field("Flags"))).empty(), "zero-byte tuple remains present");
    rows.erase(id);
}

void mixed_members_and_states() {
    FieldDefinition nested{"Position", FieldKind::tuple, true};
    nested.members = {{"X", FieldKind::number}, {"Y", FieldKind::number}};
    FieldDefinition field{"Details", FieldKind::tuple, false, true};
    field.members = {{"Label", FieldKind::text}, {"Type", FieldKind::integer_or_text}, nested, {"Visible", FieldKind::boolean}};
    auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{{"Root", {field}, {}}});
    Document document(schema, {"Root", {}, {}});
    auto root = document.root();
    check(!root.has("Details"), "optional tuple initially absent");
    root.set("Details", Null{});
    check(root.has("Details") && std::holds_alternative<Null>(root.get("Details")), "present null tuple differs from absence");
    rejects<std::invalid_argument>([&] { (void)root.member("Details", 0); }, "null tuple has no member value");
    root.set("Details", Tuple{std::u16string(20000, u'x'), std::u16string(u"custom"), Tuple{1.25, -2.5}, true});
    check(std::get<std::u16string>(root.member("Details", "Label")).size() == 20000, "named tuple text member is accessible");
    check(std::get<std::u16string>(root.member("Details", "Type")) == u"custom", "mixed integer/text member retains text type");
    check(std::get<Tuple>(root.member("Details", "Position")) == Tuple({1.25, -2.5}), "nested fixed tuple reads back");
    root.set_member("Details", "Type", 42.0);
    check(std::get<std::int64_t>(root.member("Details", "Type")) == 42, "integral input normalizes to integer union type");
    const auto before = root.get("Details");
    rejects<std::invalid_argument>([&] { root.set_member("Details", "Visible", std::int64_t{1}); }, "bad member edit rejected");
    check(root.get("Details") == before, "bad member edit leaves the entire tuple unchanged");
    rejects<std::out_of_range>([&] { root.set_member("Details", "unknown", true); }, "unknown member edit rejected");
    rejects<std::out_of_range>([&] { (void)root.member("Details", 4); }, "out-of-range member getter rejected");
    auto copied = document.clone();
    copied.root().set_member("Details", "Label", u"copy only");
    check(std::get<std::u16string>(root.member("Details", "Label")).size() == 20000, "tuple clone owns independent strings");
    root.set("Details", Null{});
    check(document.memory().text_capacity_bytes < 1024, "clearing tuple releases long string allocations");
    root.remove("Details");
    check(!root.has("Details"), "tuple can become absent again");
    root.set("Details", Tuple{u"new", std::int64_t{-1}, Tuple{0.0, 3.0}, false});
    check(std::get<std::u16string>(root.member("Details", 0)) == u"new", "tuple can be recreated without stale payload");
    document.validate(); copied.validate();
}

void integer_text_union() {
    auto layout = std::make_shared<RecordLayout>("Terminal", std::vector<FieldDefinition>{{"Type", FieldKind::integer_or_text, true, true}});
    const auto type = layout->field("Type");
    RecordPool pool(layout);
    const std::array values{FieldValue{type, std::int64_t{0}}};
    const auto row = pool.create(values);
    for (int i = 0; i != 3000; ++i) {
        pool.set(row, type, std::u16string(i % 120, char16_t(i)));
        check(pool.text(row, type).size() == std::size_t(i % 120), "union text changes retain exact length");
        pool.set(row, type, std::int64_t{-i});
        check(pool.integer(row, type) == -i, "union can switch back to integer without interpreting it as a string ID");
    }
    pool.set(row, type, u"");
    check(std::holds_alternative<std::u16string>(pool.get(row, type)), "empty text is distinct from integer zero");
    pool.set(row, type, Null{});
    check(std::holds_alternative<Null>(pool.get(row, type)), "null is distinct from empty text and zero");
    rejects<std::invalid_argument>([&] { pool.set(row, type, true); }, "boolean does not become an integer union member");
    rejects<std::invalid_argument>([&] { pool.set(row, type, 2.25); }, "fractional union value rejected");
    rejects<std::invalid_argument>([&] { pool.set(row, type, 0x1p63); }, "out-of-int64 real rejected without undefined cast");
    pool.set(row, type, -0x1p63);
    check(pool.integer(row, type) == std::numeric_limits<std::int64_t>::min(), "minimum integral real input accepted");
    pool.set(row, type, std::numeric_limits<std::int64_t>::max());
    check(pool.integer(row, type) == std::numeric_limits<std::int64_t>::max(), "integer maximum is stored exactly");
    pool.erase(row);
}

void metadata_and_validation() {
    FieldDefinition units{"Units", FieldKind::text};
    units.choices = {u"mm", u"mil", u"inch"};
    units.default_value = Value{u"mm"};
    units.description = "Measurement unit";
    FieldDefinition amount{"Size", FieldKind::number};
    amount.unit = "shared length"; amount.unit_condition = UnitCondition::nonnegative;
    amount.unit_sentinels = {std::int64_t{-1}};
    auto layout = std::make_shared<RecordLayout>("Settings", std::vector<FieldDefinition>{units, amount});
    RecordPool pool(layout);
    const auto row = pool.create({});
    check(!pool.has(row, layout->field("Units")), "schema default does not invent stored presence");
    check(std::get<std::u16string>(*layout->definition(layout->field("Units")).default_value) == u"mm", "default remains discoverable declaration metadata");
    pool.set(row, layout->field("Units"), u"inch");
    rejects<std::invalid_argument>([&] { pool.set(row, layout->field("Units"), u"unknown"); }, "declared choices enforced");
    check(pool.text(row, layout->field("Units")) == u"inch", "failed choice edit preserves current value");
    rejects<std::invalid_argument>([] { RecordLayout invalid("A", {{"Tuple", FieldKind::tuple}}); }, "untyped variable stored tuple rejected explicitly");
    rejects<std::invalid_argument>([] {
        auto field = flags("Flags", 4); field.length = 2; field.members = {{"A", FieldKind::boolean}};
        RecordLayout invalid("A", {field});
    }, "contradictory tuple shape rejected");
    rejects<std::invalid_argument>([] {
        FieldDefinition field{"Tuple", FieldKind::tuple}; field.members = {{"A", FieldKind::integer}, {"A", FieldKind::integer}};
        RecordLayout invalid("A", {field});
    }, "duplicate named tuple member rejected");
    rejects<std::invalid_argument>([] {
        FieldDefinition field{"Tuple", FieldKind::tuple}; field.members = {{"A", FieldKind::reference}};
        RecordLayout invalid("A", {field});
    }, "tuple references require explicit relationship projections");
}
}
int main() {
    try {
        packed_flags(); mixed_members_and_states(); integer_text_union(); metadata_and_validation();
        std::cout << checks << " tuple/union checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "tuple check failed: " << error.what() << '\n';
        return 1;
    }
}
