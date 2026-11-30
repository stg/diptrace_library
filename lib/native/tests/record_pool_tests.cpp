#include <diptrace/detail/record_pool.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace diptrace::detail;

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

void numeric_rows() {
    auto layout = std::make_shared<RecordLayout>("Point", std::vector<FieldSpec>{
        {"X", ScalarKind::number, true}, {"Y", ScalarKind::number, true}});
    RecordPool points(layout);
    const auto x = layout->field("X"), y = layout->field("Y");
    check(layout->row_bytes() == 2 * sizeof(double), "required points need only their two doubles");
    const std::array values{FieldValue{x, 1.25}, FieldValue{y, -2.5}};
    const auto first = points.create(values);
    std::vector<RecordId> ids{first};
    for (std::int64_t i = 1; i != 10000; ++i) {
        const std::array item{FieldValue{x, static_cast<double>(i)}, FieldValue{y, -static_cast<double>(i)}};
        ids.push_back(points.create(item));
    }
    check(points.number(first, x) == 1.25, "record survives payload relocation");
    const auto last = ids.back();
    points.erase(ids[321]);
    check(points.number(last, x) == 9999, "swap removal preserves moved row identity");
    check(!points.contains(ids[321]), "deleted identity is invalid");
    const auto replacement = points.create(values);
    check(replacement != ids[321], "reused slot has another generation");
    rejects<std::out_of_range>([&] { (void)points.get(ids[321], x); }, "deleted token cannot alias replacement");
    auto moved = std::move(points);
    check(!points.contains(first), "moved-from pool does not claim records");
    check(moved.number(first, y) == -2.5, "pool move preserves identity");
    RecordPool other(layout);
    const auto foreign = other.create(values);
    rejects<std::out_of_range>([&] { moved.set(foreign, x, 3.0); }, "foreign pool token rejected");
    rejects<std::out_of_range>([&] { moved.erase(RecordId{}); }, "default token rejected");
    rejects<std::invalid_argument>([&] { moved.remove(first, x); }, "required value cannot be removed");
    rejects<std::invalid_argument>([&] { moved.set(first, x, std::numeric_limits<double>::infinity()); }, "infinite real rejected");
    rejects<std::invalid_argument>([&] { moved.set(first, x, std::numeric_limits<double>::quiet_NaN()); }, "NaN rejected");
    const auto memory = moved.memory();
    check(memory.text_capacity_bytes == 0, "numeric rows do not allocate a string arena");
    check(memory.value_capacity_bytes + memory.identity_capacity_bytes < 50 * moved.size(),
        "point pool has bounded value and identity capacity");
    std::cout << "10000-point capacity bytes: "
              << memory.value_capacity_bytes + memory.identity_capacity_bytes << '\n';
}

void fields_and_atomicity() {
    auto layout = std::make_shared<RecordLayout>("Sample", std::vector<FieldSpec>{
        {"Name", ScalarKind::text, true}, {"Code", ScalarKind::integer, true},
        {"Enabled", ScalarKind::boolean}, {"Length", ScalarKind::number, false, true},
        {"Note", ScalarKind::text, false, true}, {"Nullable", ScalarKind::text, true, true}});
    const auto name = layout->field("Name"), code = layout->field("Code");
    const auto enabled = layout->field("Enabled"), length = layout->field("Length");
    const auto note = layout->field("Note"), nullable = layout->field("Nullable");
    RecordPool records(layout);
    const std::u16string special{u'A', 0, 0xd800, 0xdfff, u'Z'};
    const std::array values{FieldValue{name, special}, FieldValue{code, std::int64_t{42}}, FieldValue{nullable, Null{}}};
    const auto id = records.create(values);
    check(records.text(id, name) == special, "UTF16 code units and embedded NUL preserved");
    check(records.integer(id, code) == 42, "integer retains discrete type");
    check(!records.has(id, length), "optional field is initially absent");
    check(records.has(id, nullable) && std::holds_alternative<Null>(records.get(id, nullable)), "required nullable field is present");
    rejects<std::out_of_range>([&] { (void)records.get(id, length); }, "absent getter throws");
    records.set(id, length, Null{});
    check(records.has(id, length) && std::holds_alternative<Null>(records.get(id, length)), "null differs from absent");
    rejects<std::invalid_argument>([&] { (void)records.number(id, length); }, "typed getter rejects null");
    records.set(id, length, std::int64_t{7});
    check(records.number(id, length) == 7.0, "real field accepts integer input");
    records.remove(id, length);
    check(!records.has(id, length), "optional field can be removed");
    rejects<std::out_of_range>([&] { records.remove(id, length); }, "already absent deletion throws");
    records.set(id, enabled, false);
    check(records.has(id, enabled) && !records.boolean(id, enabled), "present false differs from absent");
    records.set(id, enabled, true);
    check(records.boolean(id, enabled), "boolean bit updates independently");
    const std::array invalid{FieldValue{name, std::u16string(u"changed")}, FieldValue{code, 1.5}};
    rejects<std::invalid_argument>([&] { records.update(id, invalid); }, "batch type error rejected");
    check(records.text(id, name) == special && records.integer(id, code) == 42, "failed batch leaves every value unchanged");
    const std::array duplicate{FieldValue{name, std::u16string(u"a")}, FieldValue{name, std::u16string(u"b")}};
    rejects<std::invalid_argument>([&] { records.update(id, duplicate); }, "duplicate assignment rejected");
    check(records.text(id, name) == special, "duplicate assignment is atomic");
    const auto before = records.size();
    rejects<std::invalid_argument>([&] { (void)records.create({}); }, "missing required fields rejected");
    check(records.size() == before, "failed creation adds no record");
    rejects<std::invalid_argument>([&] { records.set(id, enabled, std::int64_t{1}); }, "boolean is distinct from integer");
    rejects<std::invalid_argument>([&] { records.set(id, name, Null{}); }, "nonnull field rejects null");
    rejects<std::invalid_argument>([&] { (void)records.integer(id, name); }, "typed getter rejects another kind");
    records.set(id, note, std::u16string{});
    check(records.has(id, note) && records.text(id, note).empty(), "empty text is present");
    records.set(id, note, std::u16string(500, u'x'));
    auto owned = records.get(id, note);
    records.set(id, note, Null{});
    check(std::get<std::u16string>(owned).size() == 500, "owned scalar survives mutation");
    check(std::holds_alternative<Null>(records.get(id, note)), "text can become null");
    const auto copy = records.clone(id);
    records.set(copy, name, std::u16string(u"copy"));
    check(records.text(id, name) == special, "clone owns independent strings");
    check(records.boolean(copy, enabled) && !records.has(copy, length)
        && std::holds_alternative<Null>(records.get(copy, note)), "clone preserves optional states");
    auto other = std::make_shared<RecordLayout>("Other", std::vector<FieldSpec>{{"Name", ScalarKind::text, true}});
    rejects<std::invalid_argument>([&] { (void)records.get(id, other->field("Name")); }, "foreign field layout rejected");
    rejects<std::out_of_range>([&] { (void)layout->field("unknown"); }, "unknown named field rejected");
    rejects<std::out_of_range>([&] { (void)layout->field(layout->size()); }, "out-of-range field rejected");
    rejects<std::invalid_argument>([] { RecordPool invalid(nullptr); }, "missing layout rejected");
    rejects<std::invalid_argument>([] {
        RecordLayout invalid("Duplicate", {{"A", ScalarKind::boolean}, {"A", ScalarKind::number}});
    }, "duplicate schema names rejected");
}

void packed_states_and_empty_rows() {
    std::vector<FieldSpec> fields;
    for (int i = 0; i != 35; ++i) fields.push_back({"Flag" + std::to_string(i), ScalarKind::boolean, false, true});
    auto layout = std::make_shared<RecordLayout>("Flags", std::move(fields));
    RecordPool flags(layout);
    const auto id = flags.create({});
    check(layout->row_bytes() == 14, "35 optional nullable booleans take 105 bits");
    for (std::size_t i = 0; i != 35; ++i) {
        const auto field = layout->field(i);
        if (i % 3 == 0) flags.set(id, field, Null{});
        else flags.set(id, field, i % 3 == 1);
    }
    for (std::size_t i = 0; i != 35; ++i) {
        const auto field = layout->field(i);
        check(flags.has(id, field), "packed presence crosses byte boundaries");
        if (i % 3 == 0) check(std::holds_alternative<Null>(flags.get(id, field)), "packed null state independent");
        else check(flags.boolean(id, field) == (i % 3 == 1), "packed boolean independent");
        flags.remove(id, field);
        check(!flags.has(id, field), "packed field removal independent");
    }
    auto empty = std::make_shared<RecordLayout>("Empty", std::vector<FieldSpec>{});
    RecordPool rows(empty);
    const auto first = rows.create({}), second = rows.create({});
    rows.erase(first);
    check(rows.contains(second) && rows.size() == 1, "zero-byte row has stable identity");
    check(rows.memory().value_capacity_bytes == 0, "empty rows allocate no scalar payload");
}

void randomized_edits() {
    auto layout = std::make_shared<RecordLayout>("Item", std::vector<FieldSpec>{
        {"Label", ScalarKind::text}, {"Key", ScalarKind::integer, true}});
    const auto label = layout->field("Label"), key = layout->field("Key");
    RecordPool rows(layout);
    struct Expected { RecordId id; std::int64_t key; bool present; std::u16string label; };
    std::vector<Expected> expected;
    std::vector<RecordId> dead;
    std::mt19937 random(0x1843);
    for (std::int64_t i = 0; i != 12000; ++i) {
        const auto op = random() % 5;
        if (expected.empty() || op == 0) {
            const std::array values{FieldValue{key, i}};
            expected.push_back({rows.create(values), i, false, {}});
        } else {
            const auto index = random() % expected.size();
            auto& value = expected[index];
            if (op == 1) {
                dead.push_back(value.id);
                rows.erase(value.id);
                expected.erase(expected.begin() + static_cast<std::ptrdiff_t>(index));
            } else if (op == 2) {
                value.label.assign(random() % 150, static_cast<char16_t>(random()));
                rows.set(value.id, label, value.label);
                value.present = true;
            } else if (op == 3 && value.present) {
                rows.remove(value.id, label);
                value.present = false;
            } else {
                rows.set(value.id, key, i);
                value.key = i;
            }
        }
        check(rows.size() == expected.size(), "random edit maintains population");
        if (!expected.empty()) {
            const auto& value = expected[random() % expected.size()];
            check(rows.integer(value.id, key) == value.key, "random identity retains key");
            check(rows.has(value.id, label) == value.present, "random optional presence preserved");
            if (value.present) check(rows.text(value.id, label) == value.label, "random string content preserved");
        }
        if (!dead.empty()) check(!rows.contains(dead[random() % dead.size()]), "old generations remain invalid");
    }
    for (const auto& value : expected) {
        check(rows.integer(value.id, key) == value.key, "final keys match independent oracle");
        if (value.present) check(rows.text(value.id, label) == value.label, "final strings match independent oracle");
    }
}
} // namespace

int main() {
    try {
        numeric_rows();
        fields_and_atomicity();
        packed_states_and_empty_rows();
        randomized_edits();
        std::cout << checks << " record-pool checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "record pool check failed: " << error.what() << '\n';
        return 1;
    }
}
