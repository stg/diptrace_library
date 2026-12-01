#include <diptrace/detail/catalogue_codec.hpp>

#include <iostream>

namespace {
using namespace diptrace;
using namespace diptrace::detail;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("catalogue codec check failed: " + std::to_string(checks));
}
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Error&) { rejected = true; }
    check(rejected);
}
std::shared_ptr<const Schema> catalogue() {
    auto records = catalogue_definitions();
    records.push_back({"Root", {}, {{"Categories", {"Categories"}, 1, 1}, {"Choice", {"Choice"}, 0, std::nullopt}}});
    records.push_back({"Choice", {}, {}, {{"Category", {"CatalogCategory"}}},
        {{"CategoryName", Calculation::reference_property, "Category", "Name", 0, u""}}});
    return std::make_shared<Schema>(std::move(records));
}
Document read_asc(const std::u16string& text) {
    Assembler builder(catalogue()); std::vector<FieldValue> values;
    const auto root = builder.append(builder.type("Root"), values);
    asc::Reader input(text); (void)read_categories(input, builder, root); input.finish();
    return builder.finish();
}
Document read_binary(std::span<const std::uint8_t> bytes) {
    Assembler builder(catalogue()); std::vector<FieldValue> values;
    const auto root = builder.append(builder.type("Root"), values);
    wire::Reader input(bytes); (void)read_categories(input, builder, root);
    if (input.remaining()) throw std::invalid_argument("trailing catalogue data");
    return builder.finish();
}
std::u16string asc_text(const Document& document) {
    asc::Writer output; write_categories(output, document.root().child("Categories")); return output.finish();
}
const std::u16string initial =
    u"(Categories 2 (Category \"Passive\" 80 1 (Type \"Resistor\" 200 2"
    u" (SubType \"Array\" 500) (SubType \"Thin film\" -4))) (Category \"\" -1 0))";

void model_and_conversion() {
    auto document = read_asc(initial); document.validate();
    auto categories = document.root().child("Categories"), category = categories.child("Category");
    check(categories.child_count() == 2 && category.type() == "CatalogCategory");
    auto type = category.child("Type"), subtype = type.child("Subtype", 1);
    check(category.integer("Index") == 80 && type.integer("Index") == 200 && subtype.integer("Index") == -4);
    auto choice = document.create({"Choice", {}, {}}); document.root().append("Choice", choice);
    choice.set("Category", category);
    category.set("Name", u"Edited"); categories.child("Category", 1).move_to(categories, "Category", 0);
    subtype.set("Index", std::int64_t{700});
    check(choice.target("Category") == category && choice.text("CategoryName") == u"Edited");
    check(category.integer("Index") == 80 && categories.child("Category", 1) == category);
    document.validate();

    wire::Writer binary; write_categories(binary, categories);
    auto restored = read_binary(binary.data()); restored.validate();
    const auto expected = u"(Categories 2\n  (Category \"\" -1 0\n  )\n  (Category \"Edited\" 80 1\n    (Type \"Resistor\" 200 2\n      (SubType \"Array\" 500)\n      (SubType \"Thin film\" 700)\n    )\n  )\n)\n";
    check(asc_text(restored) == expected && asc_text(document) == expected);
    for (int i = 0; i != 3; ++i) {
        auto from_asc = read_asc(asc_text(restored));
        wire::Writer output; write_categories(output, from_asc.root().child("Categories"));
        check(output.data() == binary.data()); restored = read_binary(output.data());
    }
    // The writer's projections never disturb a source selection or its key.
    check(category.integer("Index") == 80 && subtype.integer("Index") == 700 && choice.target("Category") == category);
    auto clone = document.clone(); clone.validate();
    check(clone.root().child("Choice").target("Category") == clone.root().child("Categories").child("Category", 1));

    const std::vector<std::uint8_t> empty{0x0f, 0x42, 0x40};
    auto no_rows = read_binary(empty); check(asc_text(no_rows) == u"(Categories 0\n)\n");
    wire::Writer output; write_categories(output, no_rows.root().child("Categories")); check(output.data() == empty);
    auto sparse = read_asc(u"(Categories 2 (Category \"A\" 55 0) (Category \"B\" 55 0))");
    check(sparse.root().child("Categories").child_count() == 2); // Input keys are facts, never object identity.
}

void failures() {
    for (const auto* text : {u"(Categories -1)", u"(Categories 2 (Category \"A\" 1 0))",
            u"(Categories 0 (Category \"A\" 1 0))", u"(Categories 1 (Category \"A\" 1 1 (Type \"T\" 2 1 (Subtype \"S\" 3))))",
            u"(Categories 1 (Category \"A\" 1.5 0))", u"(Categories 1 (Category \"A\" 1 0 (Extra)))"}) {
        Assembler builder(catalogue()); std::vector<FieldValue> values;
        const auto root = builder.append(builder.type("Root"), values);
        asc::Reader input(text);
        rejects<asc::Error>([&] { (void)read_categories(input, builder, root); });
        rejects<std::logic_error>([&] { (void)builder.finish(); });
    }
    auto document = read_asc(initial);
    wire::Writer output; write_categories(output, document.root().child("Categories"));
    const auto bytes = output.data();
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        Assembler builder(catalogue()); std::vector<FieldValue> values;
        const auto root = builder.append(builder.type("Root"), values);
        wire::Reader input{std::span(bytes).first(length)};
        rejects<wire::ReadError>([&] { (void)read_categories(input, builder, root); });
        rejects<std::logic_error>([&] { (void)builder.finish(); });
    }
    document.root().child("Categories").child("Category").set("Index", std::int64_t{1} << 40);
    rejects<std::invalid_argument>([&] { wire::Writer binary; write_categories(binary, document.root().child("Categories")); });
    rejects<std::invalid_argument>([&] { asc::Writer text; write_categories(text, document.root()); });
}
}

int main() {
    try { model_and_conversion(); failures(); std::cout << checks << " catalogue codec checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
