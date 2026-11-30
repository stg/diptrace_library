#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/library_selections.hpp>

#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("selection check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Exception&) { rejected = true; }
    check(rejected);
}
std::shared_ptr<const Schema> schema() {
    auto records = detail::catalogue_definitions();
    records.push_back({"Root", {}, {{"Library", {"Library"}, 1, 1}}});
    records.push_back({"Library", {}, {{"Categories", {"Categories"}, 1, 1}, {"Entries", {"Entries"}, 1, 1}}});
    records.push_back({"Entries", {}, {{"Entry", {"Entry"}, 0, std::nullopt}}});
    RecordDefinition owner{"Entry", {{"Name", FieldKind::text, true},
        {"CategoryName", FieldKind::text}, {"CategoryIndex", FieldKind::integer}},
        {{"Rows", {"LibraryClassifications"}, 1, 1}}, {}, {}};
    detail::bind_category_selection(owner, "CategoryIndex", "CategoryName");
    records.push_back(std::move(owner));
    for (auto& record : detail::classification_definitions("Entry")) records.push_back(std::move(record));
    return std::make_shared<Schema>(std::move(records));
}
RecordInit entry(std::u16string name) {
    RecordInit rows{"LibraryClassifications", {}, {{"CategoryType", {"LibraryClassification", {}, {}}}}};
    return {"Entry", {{"Name", std::move(name)}}, {{"Rows", std::move(rows)}}};
}
RecordInit initial() {
    const auto definition = [](std::string type, std::u16string name, std::int64_t key, std::vector<ChildInit> children = {}) {
        return RecordInit{std::move(type), {{"Name", std::move(name)}, {"Index", key}}, std::move(children)};
    };
    auto sub = definition("CatalogSubtype", u"One", 21);
    auto type = definition("CatalogType", u"First", 11, {{"Subtype", sub}});
    auto alpha = definition("CatalogCategory", u"Alpha", 7, {{"Type", type}});
    auto beta = definition("CatalogCategory", u"Beta", 12, {{"Type", definition("CatalogType", u"Other", 31)}});
    RecordInit categories{"Categories", {}, {{"Category", alpha}, {"Category", beta}}};
    RecordInit entries{"Entries", {}, {{"Entry", entry(u"Example")}}};
    RecordInit library{"Library", {}, {{"Categories", categories}, {"Entries", entries}}};
    return {"Root", {}, {{"Library", library}}};
}
struct Example {
    Document document{schema(), initial()};
    Record library = document.root().child("Library");
    Record categories = library.child("Categories"), entries = library.child("Entries");
    Record owner = entries.child("Entry"), row = owner.child("Rows").child("CategoryType");
    Record alpha = categories.child("Category", 0), beta = categories.child("Category", 1);
    Record type = alpha.child("Type"), subtype = type.child("Subtype");
    void bind() { owner.set("Category", alpha); row.set("TypeDefinition", type); row.set("SubTypeDefinition", subtype); }
};

void identity_and_scope() {
    Example e; e.bind();
    e.alpha.update({{"Name", u"Renamed"}, {"Index", std::int64_t{8}}});
    e.type.update({{"Name", u"Other"}, {"Index", std::int64_t{15}}});
    e.subtype.update({{"Name", u"New"}, {"Index", std::int64_t{25}}});
    e.beta.move_to(e.categories, "Category", 0);
    check(e.owner.text("CategoryName") == u"Renamed" && e.owner.integer("CategoryIndex") == 8);
    check(e.row.text("Type") == u"Other" && e.row.integer("TypeIndex") == 15);
    check(e.row.text("SubType") == u"New" && e.row.integer("SubTypeIndex") == 25);
    rejects<ReferenceError>([&] { e.owner.update({{"Name", u"invalid"}, {"Category", e.beta}}); });
    rejects<ReferenceError>([&] { e.row.remove("TypeDefinition"); });
    rejects<ReferenceError>([&] { e.type.move_to(e.beta, "Type"); });
    check(e.owner.text("Name") == u"Example" && e.owner.target("Category") == e.alpha && e.type.parent() == e.alpha);
    Example other;
    rejects<std::out_of_range>([&] { e.owner.set("Category", other.alpha); });
    e.document.validate();
    auto clone = e.document.clone(); clone.validate();
    auto library = clone.root().child("Library");
    check(library.child("Entries").child("Entry").target("Category") == library.child("Categories").child("Category", 1));
    auto copy = e.owner.copy_to(e.entries, "Entry");
    check(copy.target("Category") == e.alpha && copy.child("Rows").child("CategoryType").target("SubTypeDefinition") == e.subtype);
    e.document.validate(); copy.erase();
    const auto population = e.document.memory().records;
    rejects<ReferenceError>([&] { (void)e.owner.clone(); });
    check(e.document.memory().records == population);
    e.row.remove("SubTypeDefinition"); e.row.remove("TypeDefinition"); e.owner.set("Category", e.beta);
    check(e.row.text("Type").empty() && e.row.integer("SubTypeIndex") == -1 && e.owner.text("CategoryName") == u"Beta");
    e.document.validate();
}

void unavailable_choices() {
    Example e;
    e.owner.set("Category", UnresolvedReference{{{"Name", u"Beta"}, {"Index", std::int64_t{7}}}});
    check(e.owner.text("CategoryName") == u"Beta" && e.owner.integer("CategoryIndex") == 7);
    rejects<ReferenceError>([&] { (void)e.owner.target("Category"); });
    rejects<ReferenceError>([&] { e.alpha.set("Name", u"Changed"); });
    auto extra = e.document.create({"CatalogCategory", {{"Name", u"Extra"}, {"Index", std::int64_t{99}}}, {}});
    rejects<ReferenceError>([&] { e.categories.append("Category", extra); });
    rejects<ReferenceError>([&] { e.beta.erase(); });
    // An order-only change does not change a selector's candidate set.
    e.beta.move_to(e.categories, "Category", 0);
    e.owner.set("Name", u"Allowed");
    e.document.validate();
    auto clone = e.document.clone(); clone.validate();
    check(clone.root().child("Library").child("Entries").child("Entry").integer("CategoryIndex") == 7);
    auto copy = e.owner.copy_to(e.entries, "Entry");
    check(copy.text("CategoryName") == u"Beta" && copy.integer("CategoryIndex") == 7); copy.erase();
    e.owner.set("Category", e.alpha);
    e.row.set("TypeDefinition", UnresolvedReference{{{"Name", u"Missing"}, {"Index", std::int64_t{42}}}});
    e.row.set("SubTypeDefinition", UnresolvedReference{{{"Name", u"Absent"}, {"Index", std::int64_t{43}}}});
    rejects<ReferenceError>([&] { e.owner.set("Category", e.beta); });
    rejects<ReferenceError>([&] { e.row.set("TypeDefinition", e.type); });
    check(e.row.text("Type") == u"Missing" && e.row.text("SubType") == u"Absent");
    e.row.remove("SubTypeDefinition"); e.row.set("TypeDefinition", e.type);
    check(e.row.text("Type") == u"First" && e.row.text("SubType").empty());
    e.document.validate();
}

void scalar_selection() {
    Example e;
    e.owner.set("CategoryName", u"Alpha");
    e.row.set("TypeIndex", 11.0); e.row.set("SubType", u"One");
    check(e.owner.target("Category") == e.alpha && e.row.target("TypeDefinition") == e.type && e.row.target("SubTypeDefinition") == e.subtype);
    rejects<ReferenceError>([&] { e.owner.update({{"Name", u"invalid"}, {"CategoryName", u"Beta"}}); });
    check(e.owner.text("Name") == u"Example" && e.owner.target("Category") == e.alpha);
    e.row.update({{"SubType", u""}, {"TypeIndex", std::int64_t{-1}}});
    e.owner.set("CategoryIndex", std::int64_t{-1});
    check(!e.owner.target("Category") && !e.row.target("TypeDefinition") && !e.row.target("SubTypeDefinition"));
    // Complete pairs select only an exact unique match; dependency order in a
    // batch is independent of the order in which callers list their fields.
    e.owner.update({{"CategoryIndex", std::int64_t{7}}, {"CategoryName", u"Alpha"}});
    e.row.update({{"SubTypeIndex", std::int64_t{21}}, {"Type", u"First"}, {"SubType", u"One"}, {"TypeIndex", std::int64_t{11}}});
    check(e.row.target("SubTypeDefinition") == e.subtype && e.row.target("TypeDefinition") == e.type);
    e.row.update({{"SubTypeIndex", std::int64_t{-1}}, {"Type", u""}});
    e.owner.update({{"CategoryName", u"Beta"}, {"CategoryIndex", std::int64_t{7}}});
    check(e.owner.text("CategoryName") == u"Beta" && e.owner.integer("CategoryIndex") == 7);
    rejects<ReferenceError>([&] { (void)e.owner.target("Category"); });
    e.owner.set("CategoryName", u"Missing");
    check(e.owner.text("CategoryName") == u"Missing" && e.owner.integer("CategoryIndex") == -1);
    e.owner.set("CategoryIndex", std::int64_t{12}); check(e.owner.target("Category") == e.beta);
    e.owner.set("Category", e.alpha);
    rejects<std::invalid_argument>([&] { e.owner.set("CategoryIndex", 1.5); });
    rejects<std::invalid_argument>([&] { e.owner.set("CategoryIndex", true); });
    rejects<std::invalid_argument>([&] { e.owner.update({{"CategoryName", u"Beta"}, {"Category", e.alpha}}); });
    rejects<std::invalid_argument>([&] { e.owner.update({{"Category", e.alpha}, {"CategoryName", u"Beta"}}); });
    check(e.owner.target("Category") == e.alpha);
    auto duplicate = e.document.create({"CatalogCategory", {{"Name", u"Alpha"}, {"Index", std::int64_t{99}}}, {}});
    e.categories.append("Category", duplicate);
    e.owner.set("CategoryName", u"Alpha");
    check(e.owner.text("CategoryName") == u"Alpha" && e.owner.integer("CategoryIndex") == -1);
    rejects<ReferenceError>([&] { (void)e.owner.target("Category"); });
    e.owner.update({{"CategoryName", u"Alpha"}, {"CategoryIndex", std::int64_t{7}}});
    check(e.owner.target("Category") == e.alpha);
    e.document.validate();
}
}

int main() {
    try { identity_and_scope(); unavailable_choices(); scalar_selection(); std::cout << checks << " selection checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
