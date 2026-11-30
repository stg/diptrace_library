#include <diptrace/model.hpp>
#include <diptrace/unit_view.hpp>

#include <array>
#include <iostream>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void units() {
    const FieldDefinition length{.name = "X", .kind = FieldKind::number, .required = true, .unit = "shared length"};
    const FieldDefinition width{.name = "Width", .kind = FieldKind::number, .required = true, .unit = "shared length",
        .unit_condition = UnitCondition::nonnegative};
    const FieldDefinition signed_length{.name = "Offset", .kind = FieldKind::number, .required = true, .unit = "shared length",
        .unit_sentinels = {Value{-1.}}};
    const FieldDefinition area{.name = "Area", .kind = FieldKind::number, .unit = "shared length squared"};
    const FieldDefinition pair{.name = "Pair", .kind = FieldKind::tuple,
        .members = {length, FieldDefinition{"Count", FieldKind::integer, true}}};
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {length}, {{"Item", {"Item"}, 1, 1}, {"Extra", {"Item"}, 0, std::nullopt}, {"Spare", {"Item"}}},
            {{"Target", {"Item"}}}},
        {"Item", {length, width, signed_length, area, pair}, {}, {},
            {{"RootX", Calculation::ancestor_property, "Root", "X", 0, Value{0.}}}},
    });
    const Document document(schema, {"Root", {{"X", 3.}}, {{"Item", {"Item",
        {{"X", 9.}, {"Width", -2.}, {"Offset", -3.}, {"Pair", Tuple{6., std::int64_t{2}}}}, {}}}}});
    auto model = document.root();
    const auto item = model.child("Item");
    model.set("Target", item);
    UnitRecord root{model, LengthUnit::mm};
    auto view = root.target("Target").value();
    require(view.model() == item && view.parent()->model() == model && view.unit() == LengthUnit::mm,
        "unit views retain identity and propagate through references and ownership");
    require(std::get<double>(view.get("X")) == 3. && std::get<double>(view.get("Width")) == -2.
        && std::get<double>(view.get("RootX")) == 1., "only declared measured quantities convert");
    const auto pair_in_mm = std::get<Tuple>(view.get("Pair"));
    require(std::get<double>(pair_in_mm[0]) == 2. && std::get<std::int64_t>(pair_in_mm[1]) == 2,
        "tuple member units follow the member schema");

    view.set("Offset", view.get("Offset"));
    require(item.number("Offset") == -3., "setting a visible value preserves its stored fact even on sentinel collision");
    view.update({{"Offset", 2.}, {"RootX", 4.}, {"Area", 2.}});
    require(model.number("X") == 12. && item.number("Area") == 18. && item.number("Offset") == 6.,
        "forwarded lengths and areas update their current storage");
    view.set("Offset", -1.);
    require(item.number("Offset") == -1., "new sentinel selection is unscaled");
    view.set("Pair", Tuple{1.25, std::int64_t{5}});
    require(std::get<double>(item.member("Pair", "X")) == 3.75 && std::get<std::int64_t>(item.member("Pair", "Count")) == 5,
        "editing a tuple converts only measured members");
    view.remove("Area");
    require(!view.has("Area"), "unit view can remove optional measured fields");

    const std::array where{Criterion{"RootX", Comparison::greater_equal, 4.}};
    require(root.one("//Item[X=3]", where).model() == item, "path and typed predicates compare in view units");
    require(select(model, "//Item[X=3]").empty() && root.find_all("Item", true, where).size() == 1,
        "canonical and display selectors use their own units");
    const auto uses = view.incoming();
    require(uses.size() == 1 && uses[0].name == "Target" && uses[0].source.model() == model
        && uses[0].source.unit() == LengthUnit::mm, "incoming relationships preserve the unit view");

    auto extra = root.add("Extra", {"Item", {{"X", 6.}, {"Width", 3.}, {"Offset", 0.}}, {}});
    require(extra.field_definition("X")->unit == "shared length" && std::get<double>(extra.get("X")) == 2.,
        "canonical record drafts attach and return views in caller units");
    auto copy = extra.copy_to(root, "Spare");
    require(copy.model() != extra.model() && copy.unit() == root.unit() && copy.get("X") == extra.get("X"),
        "copies retain units and own distinct identities");
    copy.erase();
    extra.move_to(root, "Spare");
    require(root.child_count("Extra") == 0 && root.child("Spare").model() == extra.model(),
        "reparenting through a unit view preserves identity");
    extra.detach();
    require(!extra.parent(), "detaching keeps the unit value available");
    root.append("Extra", extra);
    auto clone = extra.clone();
    require(!clone.parent() && clone.model() != extra.model() && clone.unit() == root.unit(),
        "cloning through a unit view retains the display scale");
    try { view.update({{"X", 8.}, {"Width", u"bad"}}); }
    catch (const std::invalid_argument&) {
        require(item.number("X") == 9., "invalid unit assignment cannot partially commit");
        return;
    }
    throw std::runtime_error("invalid unit edit was accepted");
}
} // namespace

int main() {
    try { units(); }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
