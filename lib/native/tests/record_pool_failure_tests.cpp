#include <diptrace/detail/record_pool.hpp>
#include <diptrace/model.hpp>
#include <diptrace/detail/assembly.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/validation.hpp>

#include <array>
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>

// This separate executable injects allocation failures without changing the
// production allocator or adding failure hooks to model/storage operations.
namespace {
thread_local std::ptrdiff_t allocation_budget = -1;
thread_local bool count_allocations = false;
thread_local std::size_t allocation_count = 0;

class FailureScope {
public:
    explicit FailureScope(std::ptrdiff_t budget) { allocation_budget = budget; }
    ~FailureScope() { allocation_budget = -1; }
};
}

void* operator new(std::size_t bytes) {
    if (count_allocations) ++allocation_count;
    if (allocation_budget == 0) throw std::bad_alloc{};
    if (allocation_budget > 0) --allocation_budget;
    if (auto* data = std::malloc(bytes == 0 ? 1 : bytes)) return data;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t bytes) { return ::operator new(bytes); }
void operator delete(void* data) noexcept { std::free(data); }
void operator delete[](void* data) noexcept { std::free(data); }
void operator delete(void* data, std::size_t) noexcept { std::free(data); }
void operator delete[](void* data, std::size_t) noexcept { std::free(data); }

using namespace diptrace::detail;

namespace {
void validate_callback_row(const diptrace::ValidationView& view, const diptrace::Record& record) {
    const auto name = view.get(record, "Name");
    if (std::get<std::u16string>(name).empty()) throw std::invalid_argument("empty callback name");
    if (view.has(record, "Note")) (void)view.get(record, "Note");
}
void validate_callback_link(const diptrace::ValidationView& view, const diptrace::Record& source, const diptrace::Record& target) {
    if (!view.boolean(target, "Enabled") || view.target(source, "Next") != target) throw diptrace::ReferenceError("invalid callback link");
    if (view.incoming(target).empty()) throw diptrace::ReferenceError("callback cannot see the complete incoming graph");
}
diptrace::Value calculate_callback_label(const diptrace::Record& record, const diptrace::ComputedField&) { return record.get("Name"); }
}

std::size_t callback_failures() {
    using namespace diptrace;
    RecordDefinition node{"Node", {{"Name", FieldKind::text, true}, {"Note", FieldKind::text}, {"Enabled", FieldKind::boolean, true}}, {},
        {{"Next", {"Node"}, {}, false, {}, validate_callback_link}},
        {{"Label", Calculation::function, {}, {}, 0, Null{}, calculate_callback_label}}};
    node.validate = validate_callback_row; node.reference_inputs = {"Enabled"};
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Node", {"Node"}, 0, std::nullopt}}, {}, {}}, std::move(node)});
    const RecordInit first{"Node", {{"Name", std::u16string(400, u'a')}, {"Note", std::u16string(600, u'n')}, {"Enabled", true}}, {}};
    const RecordInit second{"Node", {{"Name", std::u16string(400, u'b')}, {"Enabled", true}}, {}};
    const RecordInit initial{"Root", {}, {{"Node", first}, {"Node", second}}};
    const RecordInit added{"Node", {{"Name", std::u16string(800, u'c')}, {"Enabled", true}}, {}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 5; ++operation) {
        bool complete = false;
        for (std::ptrdiff_t budget = 0; budget != 256; ++budget) {
            Document document(schema, initial);
            auto source = document.root().child("Node", 0), target = document.root().child("Node", 1);
            if (operation == 2) source.set("Next", target);
            const auto population = document.memory().records;
            Record result;
            std::optional<Document> cloned;
            std::u16string label;
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation == 0) source.update({{"Name", std::u16string(800, u'd')}, {"Next", target}});
                else if (operation == 1) result = document.create(added);
                else if (operation == 2) cloned.emplace(document.clone());
                else if (operation == 3) label = source.text("Label");
                else source.remove("Note");
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures;
                if (document.memory().records != population || source.text("Name") != std::u16string(400, u'a')
                        || source.text("Note") != std::u16string(600, u'n') || source.text("Label") != std::u16string(400, u'a')
                        || (operation == 2 ? source.target("Next") != target : source.target("Next").has_value()))
                    throw std::runtime_error("failed native callback changed facts, indexes or callback lifetime state");
            } else {
                complete = true;
                if (operation == 0 && (source.target("Next") != target || source.text("Name") != std::u16string(800, u'd')))
                    throw std::runtime_error("callback edit did not commit its complete proposal");
                if (operation == 1 && (document.memory().records != population + 1 || result.text("Name") != std::u16string(800, u'c')))
                    throw std::runtime_error("callback constructor lost its unpublished record");
                if (operation == 2) {
                    cloned->validate();
                    if (cloned->root().child("Node", 0).target("Next") != cloned->root().child("Node", 1))
                        throw std::runtime_error("callback clone did not see its remapped references");
                }
                if (operation == 3 && label != std::u16string(400, u'a')) throw std::runtime_error("callback calculation returned the wrong value");
                if (operation == 4 && source.has("Note")) throw std::runtime_error("callback optional removal did not commit");
                break;
            }
        }
        if (!complete) throw std::runtime_error("callback failure coverage did not reach commit");
    }
    return failures;
}

std::size_t forwarded_edit_failures() {
    using namespace diptrace;
    std::size_t failures = 0;
    for (const bool same_pool : {false, true}) {
        const std::string owner_type = same_pool ? "Node" : "Owner";
        RecordDefinition node{"Node", {{"Name", FieldKind::text, true}, {"Note", FieldKind::text}},
            {{"Child", {"Node"}, 0, std::nullopt}}, {{"Next", {"Node"}}}, {
                {"ParentName", Calculation::ancestor_property, owner_type, "Name", 0, u""},
                {"ParentNote", Calculation::ancestor_property, owner_type, "Note", 0, u""},
                {"ParentNext", Calculation::ancestor_property, owner_type, "Next", 0, Null{}}}};
        std::vector<RecordDefinition> records{
            {"Root", {}, {{"Owner", {owner_type}, 1, 1}, {"Target", {"Node"}, 2, 2}}}, std::move(node)};
        if (!same_pool) records.push_back({"Owner", {{"Name", FieldKind::text, true}, {"Note", FieldKind::text}},
            {{"Child", {"Node"}, 0, std::nullopt}}, {{"Next", {"Node"}}}});
        const auto schema = std::make_shared<Schema>(std::move(records));
        const RecordInit target{"Node", {{"Name", u"Target"}}, {}};
        const RecordInit parent{owner_type, {{"Name", std::u16string(400, u'a')}},
            {{"Child", {"Node", {{"Name", std::u16string(400, u'b')}}, {}}}}};
        const RecordInit initial{"Root", {}, {{"Owner", parent}, {"Target", target}, {"Target", target}}};
        for (int operation = 0; operation != 3; ++operation) {
            bool complete = false;
            std::size_t operation_failures = 0;
            for (std::ptrdiff_t budget = 0; budget != 512; ++budget) {
                Document document(schema, initial);
                auto owner = document.root().child("Owner"), child = owner.child("Child");
                auto first = document.root().child("Target"), second = document.root().child("Target", 1);
                if (operation == 2) { owner.set("Next", first); child.set("Next", first); }
                const Value choice = operation == 1
                    ? Value{UnresolvedReference{{{"Name", std::u16string(300, u'u')}}}} : Value{second};
                const std::array edits{NamedValue{"Name", std::u16string(600, u'c')},
                    NamedValue{"ParentName", std::u16string(800, u'd')},
                    NamedValue{"Note", std::u16string(500, u'e')},
                    NamedValue{"ParentNote", std::u16string(700, u'f')},
                    NamedValue{"Next", choice}, NamedValue{"ParentNext", choice}};
                bool failed = false;
                try { FailureScope inject(budget); child.update(edits); }
                catch (const std::bad_alloc&) { failed = true; }
                document.validate();
                if (failed) {
                    ++failures; ++operation_failures;
                    if (owner.text("Name") != std::u16string(400, u'a') || child.text("Name") != std::u16string(400, u'b')
                            || owner.has("Note") || child.has("Note") || !second.incoming().empty()
                            || (operation == 2 ? owner.target("Next") != first || child.target("Next") != first || first.incoming().size() != 2
                                               : owner.target("Next").has_value() || child.target("Next").has_value() || !first.incoming().empty()))
                        throw std::runtime_error("failed forwarded edit partially changed another row, pool or incoming index");
                } else {
                    complete = true;
                    if (owner.text("Name") != std::u16string(800, u'd') || child.text("Name") != std::u16string(600, u'c')
                            || owner.text("Note") != std::u16string(700, u'f') || child.text("Note") != std::u16string(500, u'e')
                            || !first.incoming().empty()) throw std::runtime_error("forwarded commit lost scalar facts");
                    if (operation == 1) {
                        if (!std::holds_alternative<UnresolvedReference>(owner.get("Next"))
                                || !std::holds_alternative<UnresolvedReference>(child.get("Next")) || !second.incoming().empty())
                            throw std::runtime_error("forwarded commit lost unresolved selections");
                    } else if (owner.target("Next") != second || child.target("Next") != second || second.incoming().size() != 2)
                        throw std::runtime_error("forwarded commit lost primary or incoming references");
                    break;
                }
            }
            if (!complete || !operation_failures) throw std::runtime_error("forwarded allocation test did not reach commit");
        }
    }
    return failures;
}

std::size_t indexed_choice_failures() {
    using namespace diptrace;
    ReferenceDefinition choice{"UserField", {"UserField"}, "Component", false,
        SelectionScope{false, "Component", {}, {"UserFields"}, "UserField"}};
    choice.indexed = IndexedChoice{"FontType", 20, 0, true, NamedValue{"Type", std::int64_t{10}}};
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Component", {"Component"}, 1, std::nullopt}}},
        {"Component", {}, {{"UserFields", {"UserFields"}, 1, 1}, {"Shapes", {"Shapes"}, 1, 1}}},
        {"UserFields", {}, {{"UserField", {"UserField"}, 0, std::nullopt}}},
        {"UserField", {{"Name", FieldKind::text, true}}, {}},
        {"Shapes", {}, {{"Shape", {"Shape"}, 0, std::nullopt}}},
        {"Shape", {{"Type", FieldKind::integer, true}, {"Text", FieldKind::text, true}}, {}, {choice}}});
    const RecordInit drawing{"Shape", {{"Type", std::int64_t{10}}, {"Text", std::u16string(400, u'a')}, {"FontType", std::int64_t{0}}}, {}};
    const RecordInit parent{"Component", {}, {
        {"UserFields", {"UserFields", {}, {{"UserField", {"UserField", {{"Name", u"A"}}, {}}},
                                            {"UserField", {"UserField", {{"Name", u"B"}}, {}}}}}},
        {"Shapes", {"Shapes", {}, {{"Shape", drawing}}}}}};
    const RecordInit initial{"Root", {}, {{"Component", parent}}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 8; ++operation) {
        bool complete = false;
        std::size_t operation_failures = 0;
        for (std::ptrdiff_t budget = 0; budget != 1024; ++budget) {
            Document document(schema, initial);
            auto owner = document.root().child("Component"), shapes = owner.child("Shapes"), source = shapes.child("Shape");
            auto first = owner.child("UserFields").child("UserField"), second = owner.child("UserFields").child("UserField", 1);
            Record pending, copied;
            if (operation == 2) source.update({{"Type", std::int64_t{1}}, {"FontType", std::int64_t{21}}});
            if (operation == 4) source.remove("FontType");
            if (operation == 5 || operation == 6) source.set("UserField", first);
            if (operation == 3 || operation == 7) {
                auto data = drawing; data.values.back().value = std::int64_t{21}; pending = document.create(data);
            }
            const auto population = document.memory().records;
            const auto old_type = source.integer("Type");
            const auto old_code = source.get("FontType", Null{});
            const auto old_target = source.target("UserField");
            const auto incoming = first.incoming().size();
            const std::array edits{NamedValue{"FontType", std::int64_t{operation == 1 ? 42 : 21}},
                                  NamedValue{"Text", std::u16string(800, u'b')}};
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation < 2) source.update(edits);
                else if (operation == 2) source.set("Type", std::int64_t{10});
                else if (operation == 3) shapes.append("Shape", pending);
                else if (operation == 4) source.set("UserField", second);
                else if (operation == 5) source.remove("FontType");
                else if (operation == 6) copied = owner.copy_to(document.root(), "Component");
                else copied = pending.copy_to(shapes, "Shape");
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures; ++operation_failures;
                if (document.memory().records != population || source.integer("Type") != old_type
                        || source.get("FontType", Null{}) != old_code || source.target("UserField") != old_target
                        || source.text("Text") != std::u16string(400, u'a') || first.incoming().size() != incoming
                        || !second.incoming().empty() || (pending.valid() && (pending.parent() || pending.target("UserField") || pending.integer("FontType") != 21)))
                    throw std::runtime_error("failed indexed choice changed facts, ownership or reference indexes");
            } else {
                complete = true;
                if (operation == 1) {
                    if (source.integer("FontType") != 42 || !std::holds_alternative<UnresolvedReference>(source.get("UserField")))
                        throw std::runtime_error("indexed choice lost its unavailable selection");
                } else if (operation == 3) {
                    if (pending.parent() != shapes || pending.target("UserField") != second)
                        throw std::runtime_error("indexed choice attachment did not bind atomically");
                } else if (operation == 5) {
                    if (source.has("FontType") || source.target("UserField") || !first.incoming().empty())
                        throw std::runtime_error("indexed choice removal retained presence or incoming data");
                } else if (operation == 6) {
                    if (copied.child("Shapes").child("Shape").target("UserField") != copied.child("UserFields").child("UserField")
                            || first.incoming().size() != 1)
                        throw std::runtime_error("indexed choice component copy lost remapped identity");
                } else if (operation == 7) {
                    if (copied.parent() != shapes || copied.target("UserField") != second || pending.parent() || pending.target("UserField"))
                        throw std::runtime_error("indexed choice pending copy changed its source");
                } else if (source.target("UserField") != second || source.integer("FontType") != 21)
                    throw std::runtime_error("indexed choice did not commit its selected identity");
                break;
            }
        }
        if (!complete || !operation_failures) throw std::runtime_error("indexed choice allocation coverage did not reach commit");
    }
    return failures;
}

std::size_t selection_failures() {
    using namespace diptrace;
    auto definitions = catalogue_definitions();
    definitions.push_back({"Root", {}, {{"Categories", {"Categories"}, 1, 1}, {"Source", {"Source"}, 1, std::nullopt}}});
    definitions.push_back({"Source", {{"Name", FieldKind::text, true}}, {},
        {{"Category", {"CatalogCategory"}, {}, false, SelectionScope{true, {}, {}, {"Categories"}, "Category"}}},
        {{"CategoryName", Calculation::selection_property, "Category", "Name", 0, u""},
         {"CategoryIndex", Calculation::selection_property, "Category", "Index", 0, std::int64_t{-1}}}});
    const auto schema = std::make_shared<Schema>(std::move(definitions));
    const RecordInit alpha_definition{"CatalogCategory", {{"Name", u"Alpha"}, {"Index", std::int64_t{7}}}, {}};
    const RecordInit beta_definition{"CatalogCategory", {{"Name", u"Beta"}, {"Index", std::int64_t{12}}}, {}};
    const RecordInit categories{"Categories", {}, {{"Category", alpha_definition}, {"Category", beta_definition}}};
    const RecordInit source_definition{"Source", {{"Name", std::u16string(400, u'a')}}, {}};
    const RecordInit initial{"Root", {}, {{"Categories", categories}, {"Source", source_definition}}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 3; ++operation) {
        bool complete = false;
        for (std::ptrdiff_t budget = 0; budget != 256; ++budget) {
            Document document(schema, initial);
            auto source = document.root().child("Source"), group = document.root().child("Categories");
            auto alpha = group.child("Category", 0), beta = group.child("Category", 1);
            source.set("Category", alpha);
            const auto population = document.memory().records;
            const std::array edits{NamedValue{"Name", std::u16string(800, u'b')},
                NamedValue{"CategoryName", operation == 0 ? u"Beta" : u"Unknown"}};
            Record result;
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation < 2) source.update(edits);
                else result = source.copy_to(document.root(), "Source");
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures;
                if (document.memory().records != population || source.text("Name") != std::u16string(400, u'a')
                        || source.target("Category") != alpha || alpha.incoming().size() != 1 || !beta.incoming().empty())
                    throw std::runtime_error("failed selection edit changed facts or lookup indexes");
            } else {
                complete = true;
                if (operation == 0 && (source.target("Category") != beta || source.text("Name") != std::u16string(800, u'b')))
                    throw std::runtime_error("successful scalar selection did not choose its identity");
                if (operation == 1 && (source.text("CategoryName") != u"Unknown" || source.integer("CategoryIndex") != -1
                        || !std::holds_alternative<UnresolvedReference>(source.get("Category"))))
                    throw std::runtime_error("unknown scalar selection did not retain its meaningful pair");
                if (operation == 2 && (result.target("Category") != alpha || document.memory().records != population + 1))
                    throw std::runtime_error("selected record copy has incorrect relationships");
                break;
            }
        }
        if (!complete) throw std::runtime_error("selection allocation coverage did not reach commit");
    }
    return failures;
}

std::size_t assembly_failures() {
    using namespace diptrace;
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Item", {"Item"}, 1, std::nullopt}}},
        {"Item", {{"Name", FieldKind::text, true}}, {}, {{"Next", {"Item"}}}},
    });
    std::size_t failures = 0;
    for (int operation = 0; operation != 2; ++operation) {
        bool complete = false;
        for (std::ptrdiff_t budget = 0; budget != 128; ++budget) {
            Assembler builder(schema); std::vector<FieldValue> values;
            const auto root = builder.append(builder.type("Root"), values);
            const auto item = builder.type("Item");
            const auto name = builder.field(item, "Name");
            values = {{name, std::u16string(400, u'a')}};
            const auto a = builder.append(item, values, root, "Item");
            values = {{name, std::u16string(800, u'b')}};
            const auto b = builder.append(item, values, root, "Item");
            builder.resolve(a, "Next", b);
            values = {{name, std::u16string(1200, u'c')}};
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation == 0) (void)builder.append(item, values, root, "Item");
                else { auto document = builder.finish(); }
            } catch (const std::bad_alloc&) { failed = true; }
            if (failed) {
                ++failures;
                bool aborted = false;
                try { (void)builder.finish(); } catch (const std::logic_error&) { aborted = true; }
                if (!aborted) throw std::runtime_error("failed ingestion published a partial design");
            } else {
                complete = true;
                if (operation == 0) {
                    auto document = builder.finish(); document.validate();
                    if (document.memory().records != 4 || document.root().child("Item", 2).text("Name") != std::u16string(1200, u'c'))
                        throw std::runtime_error("assembled string was not transferred correctly");
                }
                break;
            }
        }
        if (!complete) throw std::runtime_error("assembly failure coverage did not reach publication");
    }

    const auto points = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Geometry", {}, {{"Point", {"Point"}, 0, std::nullopt}}},
        {"Point", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}}, {}},
    });
    Assembler builder(points); std::vector<FieldValue> values;
    const auto root = builder.append(builder.type("Geometry"), values);
    const auto type = builder.type("Point");
    values = {{builder.field(type, "X"), 1.}, {builder.field(type, "Y"), 2.}};
    allocation_count = 0; count_allocations = true;
    for (unsigned i = 0; i != 10'001; ++i) (void)builder.append(type, values, root, "Point");
    count_allocations = false;
    // Geometric pool growth, not an allocation for every numerical row/field.
    if (allocation_count >= 128) throw std::runtime_error("numeric ingestion allocated per record");
    std::cout << "10001 direct numeric rows allocated " << allocation_count << " times in total\n";
    auto document = builder.finish(); document.validate();
    if (document.memory().records != 10'002) throw std::runtime_error("numeric ingestion lost rows");
    return failures;
}

std::size_t model_failures() {
    using namespace diptrace;
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Group", {"Group"}, 0, std::nullopt}}},
        {"Group", {{"Name", FieldKind::text, true}, {"Comment", FieldKind::text}},
            {{"Item", {"Point"}, 0, std::nullopt}}},
        {"Point", {{"X", FieldKind::number, true}, {"Y", FieldKind::number, true}}, {}},
    });
    const RecordInit leaf{"Point", {{"X", 1.25}, {"Y", -1.25}}, {}};
    const RecordInit subtree{"Group", {{"Name", std::u16string(400, u'a')}}, {{"Item", leaf}, {"Item", leaf}}};
    const RecordInit root{"Root", {}, {{"Group", subtree}, {"Group", {"Group", {{"Name", u"empty"}}, {}}}}};
    const std::array edits{NamedValue{"Name", std::u16string(800, u'b')}, NamedValue{"Comment", std::u16string(600, u'c')}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 4; ++operation) {
        bool complete = false;
        std::size_t operation_failures = 0;
        for (std::ptrdiff_t budget = 0; budget != 128; ++budget) {
            Document document(schema, root);
            auto left = document.root().child("Group", 0), right = document.root().child("Group", 1);
            auto item = left.child("Item");
            const auto population = document.memory().records;
            Record result;
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation == 0) result = document.create(subtree);
                else if (operation == 1) result = left.clone();
                else if (operation == 2) item.move_to(right, "Item");
                else left.update(edits);
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures; ++operation_failures;
                if (document.memory().records != population || left.child_count() != 2 || right.child_count() != 0
                        || item.parent() != left || item.number("X") != 1.25
                        || left.text("Name") != std::u16string(400, u'a') || left.has("Comment"))
                    throw std::runtime_error("failed native model edit changed the current design");
            } else {
                complete = true;
                if ((operation == 0 || operation == 1) && (!result.valid() || result.child_count() != 2
                        || document.memory().records != population + 3))
                    throw std::runtime_error("successful native subtree construction has wrong data");
                if (operation == 2 && (item.parent() != right || left.child_count() != 1 || right.child_count() != 1))
                    throw std::runtime_error("successful native move has wrong ownership");
                if (operation == 3 && (left.text("Name").size() != 800 || left.text("Comment").size() != 600))
                    throw std::runtime_error("successful native update has wrong values");
                break;
            }
        }
        if (!complete || operation_failures == 0) throw std::runtime_error("model allocation boundary was not exercised");
    }
    Document document(schema, root);
    const auto population = document.memory().records;
    auto detached = document.create(subtree);
    auto retained = detached.child("Item");
    {
        FailureScope inject(0);
        detached = {};
        retained = {};
    }
    if (document.memory().records != population) throw std::runtime_error("allocation-free detached reclamation leaked data");
    document.validate();
    return failures;
}

std::size_t reference_failures() {
    using namespace diptrace;
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Group", {"Group"}, 0, std::nullopt}}},
        {"Group", {}, {{"Item", {"Target", "Source"}, 0, std::nullopt}}},
        {"Target", {{"Name", FieldKind::text, true}}, {}},
        {"Source", {{"Name", FieldKind::text, true}}, {}, {
            {"A", {"Target"}, "Group"}, {"B", {"Target"}, "Group"}}, {
            {"Label", Calculation::reference_property, "A", "Name", 0, u""},
            {"UnresolvedAIndex", Calculation::reference_selector, "A", "Index"}}},
    });
    RecordInit group{"Group", {}, {
        {"Item", {"Target", {{"Name", u"one"}}, {}}},
        {"Item", {"Target", {{"Name", u"two"}}, {}}},
        {"Item", {"Source", {{"Name", u"original"}}, {}}}}};
    const RecordInit root{"Root", {}, {{"Group", std::move(group)}}};
    const UnresolvedReference unavailable{{{"Index", std::int64_t{42}},
        {"Name", std::u16string(500, u'x')}, {"Path", Tuple{std::int64_t{1}, std::u16string(400, u'p')}}}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 7; ++operation) {
        bool complete = false;
        std::size_t operation_failures = 0;
        for (std::ptrdiff_t budget = 0; budget != 512; ++budget) {
            Document document(schema, root);
            auto owner = document.root().child("Group");
            auto first = owner.child("Item", 0), second = owner.child("Item", 1), source = owner.child("Item", 2);
            source.update({{"A", first}, {"B", first}});
            const auto population = document.memory().records;
            const std::array edits{NamedValue{"Name", std::u16string(800, u'b')}, NamedValue{"A", second}};
            Record copied;
            std::optional<Document> independent;
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation == 0) source.update(edits);
                else if (operation == 1) source.set("A", unavailable);
                else if (operation == 2) copied = source.copy_to(owner, "Item");
                else if (operation == 3) copied = owner.clone();
                else if (operation == 4) independent.emplace(document.clone());
                else if (operation == 5) source.remove("A");
                else source.set("UnresolvedAIndex", std::int64_t{17});
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures; ++operation_failures;
                if (source.target("A") != first || source.target("B") != first || first.incoming().size() != 2
                        || !second.incoming().empty() || owner.child_count() != 3 || source.text("Name") != u"original"
                        || document.memory().records != population)
                    throw std::runtime_error("failed reference operation changed facts, ownership or reverse indexes");
            } else {
                complete = true;
                if (operation == 0 && (source.target("A") != second || source.text("Name").size() != 800
                        || first.incoming().size() != 1 || second.incoming().size() != 1))
                    throw std::runtime_error("successful retarget has wrong primary/reverse data");
                if (operation == 1 && (!std::holds_alternative<UnresolvedReference>(source.get("A"))
                        || first.incoming().size() != 1))
                    throw std::runtime_error("successful unresolved replacement has wrong data");
                if (operation == 2 && (copied.target("A") != first || first.incoming().size() != 4
                        || document.memory().records != population + 1))
                    throw std::runtime_error("successful attached copy lost its external associations");
                if (operation == 3 && (copied.child("Item", 2).target("A") != copied.child("Item", 0)
                        || document.memory().records != population + 4 || first.incoming().size() != 2))
                    throw std::runtime_error("successful clone did not remap internal associations");
                if (operation == 4) {
                    independent->validate();
                    auto group = independent->root().child("Group");
                    if (group.child("Item", 2).target("A") != group.child("Item", 0) || document.memory().records != population)
                        throw std::runtime_error("successful whole clone has wrong reference ownership");
                }
                if (operation == 5 && (source.target("A") || first.incoming().size() != 1))
                    throw std::runtime_error("successful clear retained a reverse reference");
                if (operation == 6 && (source.integer("UnresolvedAIndex") != 17 || first.incoming().size() != 1))
                    throw std::runtime_error("successful selector edit retained a resolved target");
                break;
            }
        }
        if (!complete || !operation_failures) throw std::runtime_error("reference failure boundary was not exercised");
    }
    return failures;
}

std::size_t tuple_failures() {
    using namespace diptrace;
    FieldDefinition position{"Position", FieldKind::tuple, true};
    position.members = {{"X", FieldKind::number}, {"Y", FieldKind::number}};
    FieldDefinition details{"Details", FieldKind::tuple, false, true};
    details.members = {{"Label", FieldKind::text}, {"Type", FieldKind::integer_or_text}, position};
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {details, {"Type", FieldKind::integer_or_text, true, true}}, {}}});
    const RecordInit initial{"Root", {{"Details", Tuple{u"old", std::int64_t{-1}, Tuple{1.25, 2.5}}},
                                      {"Type", std::int64_t{0}}}, {}};
    const Value old = Tuple{u"old", std::int64_t{-1}, Tuple{1.25, 2.5}};
    const Value edited = Tuple{std::u16string(800, u'b'), std::u16string(600, u'c'), Tuple{3.5, 4.75}};
    const Value text = std::u16string(500, u'd');
    const std::array batch{NamedValue{"Details", edited}, NamedValue{"Type", text}};
    std::size_t failures = 0;
    for (int operation = 0; operation != 3; ++operation) {
        bool complete = false;
        std::size_t operation_failures = 0;
        for (std::ptrdiff_t budget = 0; budget != 256; ++budget) {
            Document document(schema, initial);
            auto root = document.root();
            Record copied;
            bool failed = false;
            try {
                FailureScope inject(budget);
                if (operation == 0) root.update(batch);
                else if (operation == 1) root.set_member("Details", "Type", text);
                else copied = root.clone();
            } catch (const std::bad_alloc&) { failed = true; }
            document.validate();
            if (failed) {
                ++failures; ++operation_failures;
                if (root.get("Details") != old || root.integer("Type") != 0 || document.memory().records != 1)
                    throw std::runtime_error("failed tuple operation changed current data or leaked a row");
            } else {
                complete = true;
                if (operation == 0 && (root.get("Details") != edited || root.get("Type") != text))
                    throw std::runtime_error("successful tuple batch has wrong values");
                if (operation == 1 && root.member("Details", "Type") != text)
                    throw std::runtime_error("successful tuple member edit has wrong value");
                if (operation == 2 && (!copied.valid() || copied.get("Details") != old || copied == root))
                    throw std::runtime_error("successful tuple clone has wrong values or identity");
                break;
            }
        }
        if (!complete || !operation_failures) throw std::runtime_error("tuple failure boundary was not exercised");
    }
    Document document(schema, initial);
    auto root = document.root();
    root.update(batch);
    auto copy = root.clone();
    {
        FailureScope inject(0);
        copy = {};
        root.remove("Details");
    }
    if (document.memory().records != 1 || root.has("Details")) throw std::runtime_error("tuple/string cleanup was not allocation-free");
    document.validate();
    return failures;
}

int main() {
    try {
        auto layout = std::make_shared<RecordLayout>("AllocationCase", std::vector<FieldSpec>{
            {"Name", ScalarKind::text, true}, {"Value", ScalarKind::number, true},
            {"Other", ScalarKind::text}});
        const auto name = layout->field("Name"), value = layout->field("Value"), other = layout->field("Other");
        const std::array initial{FieldValue{name, std::u16string(400, u'a')}, FieldValue{value, 1.25}};
        const std::array edited{FieldValue{name, std::u16string(800, u'b')}, FieldValue{value, 9.5},
                                FieldValue{other, std::u16string(600, u'c')}};
        std::size_t failures = 0;
        const Scalar copy_source = std::u16string(400, u's');
        Scalar copy_target = std::u16string(400, u't');
        for (int copying = 0; copying != 2; ++copying) {
            bool caught = false;
            try {
                FailureScope inject(0);
                if (copying == 0) { const Scalar copy = copy_source; }
                else copy_target = copy_source;
            } catch (const std::bad_alloc&) { caught = true; }
            if (!caught || std::get<std::u16string>(copy_source).front() != u's'
                    || std::get<std::u16string>(copy_target).front() != u't')
                throw std::runtime_error("allocating value copy did not preserve both operands on failure");
            ++failures;
        }
        for (int operation = 0; operation != 3; ++operation) {
            bool completed = false;
            std::size_t operation_failures = 0;
            for (std::ptrdiff_t budget = 0; budget != 64; ++budget) {
                RecordPool records(layout);
                const auto first = records.create(initial), second = records.create(initial);
                bool failed = false;
                try {
                    FailureScope inject(budget);
                    if (operation == 0) (void)records.create(edited);
                    else if (operation == 1) records.update(first, edited);
                    else records.erase(first);
                } catch (const std::bad_alloc&) { failed = true; }
                if (!records.contains(second) || records.number(second, value) != 1.25
                        || records.text(second, name).size() != 400)
                    throw std::runtime_error("allocation failure changed an unrelated record");
                if (failed) {
                    ++failures;
                    ++operation_failures;
                    if (records.size() != 2 || !records.contains(first)
                            || records.number(first, value) != 1.25
                            || records.text(first, name).size() != 400
                            || records.text(first, name).front() != u'a' || records.has(first, other))
                        throw std::runtime_error("allocation failure partially committed stored facts");
                } else {
                    completed = true;
                    if (operation == 0 && records.size() != 3)
                        throw std::runtime_error("successful creation has wrong population");
                    if (operation == 1 && (records.number(first, value) != 9.5
                            || records.text(first, name).size() != 800
                            || records.text(first, other).size() != 600))
                        throw std::runtime_error("successful update has wrong values");
                    if (operation == 2 && (records.contains(first) || records.size() != 1))
                        throw std::runtime_error("successful removal has wrong population");
                    break;
                }
            }
            if (!completed || (operation != 2 && operation_failures == 0))
                throw std::runtime_error("allocation failure coverage did not reach commit boundary");
            if (operation == 2 && operation_failures != 0)
                throw std::runtime_error("record removal unexpectedly allocated");
        }
        std::cout << failures << " injected allocation failures left records unchanged\n";
        std::cout << model_failures() << " injected allocation failures left native model edits unchanged\n";
        std::cout << reference_failures() << " injected allocation failures left reference operations unchanged\n";
        std::cout << tuple_failures() << " injected allocation failures left tuple/union operations unchanged\n";
        std::cout << assembly_failures() << " injected allocation failures aborted unpublished ingestion\n";
        std::cout << selection_failures() << " injected allocation failures left selections unchanged\n";
        std::cout << callback_failures() << " injected allocation failures left native callbacks atomic\n";
        std::cout << forwarded_edit_failures() << " injected allocation failures left multi-record edits atomic\n";
        std::cout << indexed_choice_failures() << " injected allocation failures left indexed choices atomic\n";
        return 0;
    } catch (const std::exception& error) {
        allocation_budget = -1;
        count_allocations = false;
        std::cerr << error.what() << '\n';
        return 1;
    }
}
