#include <diptrace/model.hpp>
#include <diptrace/query.hpp>

#include <array>
#include <iostream>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void search() {
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Group", {"Group"}, 0, {}}}},
        {"Group", {}, {{"Group", {"Group"}, 0, {}}, {"Item", {"Item"}, 0, {}}}},
        {"Item", {{"Name", FieldKind::text, true}, {"Count", FieldKind::integer, true},
            {"Position", FieldKind::number, true}, {"Flag", FieldKind::boolean, false}}, {}},
    });
    const Document document(schema, {"Root", {}, {
        {"Group", {"Group", {}, {
            {"Item", {"Item", {{"Name", u"A/]'B"}, {"Count", std::int64_t{9007199254740993}}, {"Position", -0.5}, {"Flag", true}}, {}}},
            {"Group", {"Group", {}, {
                {"Item", {"Item", {{"Name", u"Nested"}, {"Count", std::int64_t{9007199254740992}}, {"Position", 1.25}}, {}}},
            }}},
        }}},
        {"Group", {"Group", {}, {
            {"Item", {"Item", {{"Name", u"Last"}, {"Count", std::int64_t{3}}, {"Position", 5.0}, {"Flag", false}}, {}}},
        }}},
    }});
    const auto root = document.root();
    const auto first = root.child("Group").child("Item");
    const auto nested = root.child("Group").child("Group").child("Item");
    const auto last = root.child("Group", 1).child("Item");
    require(select(root, "//Group//Item") == std::vector{first, nested, last}, "preorder and overlapping descendant deduplication");
    require(select(root, "Group//Item[1]") == std::vector{first, last}, "ordinal applies within each search scope");
    require(one(root, "Group[1]/*[2]/Item") == nested, "wildcard ordinal sees all child kinds");
    require(one(last, "/Group[1]/Item[Name='A/]''B']") == first, "absolute lookup, delimiters and doubled quote");
    require(one(nested, "/") == root && one(root, "//Item[Flag=TrUe]") == first, "root and boolean syntax");
    require(one(root, "//Item[Count=9007199254740993]") == first, "large integer exactness");
    require(one(root, "//Item[Count=9007199254740992.0]") == nested, "mixed integer and real exactness");
    require(one(root, "//Item[Position=+1.25e0]") == nested, "positive scientific notation");
    const std::array numeric{Criterion{"Count", Comparison::greater, 9007199254740992.0},
                             Criterion{"Position", Comparison::less, std::int64_t{0}}};
    require(find_all(root, "Item", true, numeric) == std::vector{first}, "typed comparisons and conjunction");
    const std::array absent{Criterion{"Flag", Comparison::absent}};
    require(one(root, "//Item", absent) == nested, "absence differs from false");
    const std::array has_flag{Criterion{"Flag", Comparison::not_equal, true}};
    require(one(root, "//Item", has_flag) == last, "an absent field fails not-equal");
    for (const std::string_view invalid : {"", "//", "Group/", "Group[0]", "NoMatch/Item[Count=inf]",
            "Group[Name='broken]", "Group[Name=3]]", "Group[@0=2]", "Group[Count=999999999999999999999]"}) {
        try { (void)select(root, invalid); }
        catch (const std::invalid_argument&) { continue; }
        throw std::runtime_error("invalid path accepted");
    }
    try { (void)one(root, "//Item"); }
    catch (const std::out_of_range&) { return; }
    throw std::runtime_error("one accepted multiple matches");
}
}

int main() {
    try { search(); }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
