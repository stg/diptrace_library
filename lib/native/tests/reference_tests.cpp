#include <diptrace/model.hpp>

#include <iostream>
#include <limits>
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
        {"Library", {}, {{"Pattern", {"Pattern"}, 0, std::nullopt}, {"Bare", {"Bare"}, 0, std::nullopt}}},
        {"Pattern", {{"Name", FieldKind::text, true}}, {
            {"Pads", {"Pads"}, 1, 1}, {"Shapes", {"Shapes"}, 1, 1}, {"Groups", {"Groups"}, 1, 1}}},
        {"Pads", {}, {{"Pad", {"Pad"}, 0, std::nullopt}}, {}, {{"Size", Calculation::child_count, "Pad"}}},
        {"Shapes", {}, {{"Shape", {"Shape"}, 0, std::nullopt}}},
        {"Groups", {}, {{"Group", {"Group"}, 0, std::nullopt}}},
        {"Pad", {{"Name", FieldKind::text, true}}, {}, {{"Group", {"Group"}, "Pattern"}}, {
            {"Id", Calculation::ordinal, {}, {}, 1},
            {"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}},
            {"GroupName", Calculation::reference_property, "Group", "Name", 0, u""}}},
        {"Group", {{"Name", FieldKind::text, true}}, {}, {}, {{"Id", Calculation::ordinal}}},
        {"Shape", {{"Name", FieldKind::text, true}}, {}, {
            {"Pad", {"Pad"}, "Pattern"}, {"Group", {"Group"}, "Pattern"}}, {
            {"PadId", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}},
            {"PadName", Calculation::reference_property, "Pad", "Name", 0, u""},
            {"UnresolvedPadId", Calculation::reference_selector, "Pad", "Index"},
            {"UnresolvedPadName", Calculation::reference_selector, "Pad", "Name"}}},
        {"Bare", {{"Name", FieldKind::text, true}}, {}, {{"Next", {"Bare"}, {}}}},
    });
}
RecordInit pattern(std::u16string name) {
    const auto named = [](std::string type, std::u16string name) {
        return RecordInit{std::move(type), {{"Name", std::move(name)}}, {}};
    };
    RecordInit pads{"Pads", {}, {{"Pad", named("Pad", u"one")}, {"Pad", named("Pad", u"two")}}};
    RecordInit shapes{"Shapes", {}, {{"Shape", named("Shape", u"drawing")}}};
    RecordInit groups{"Groups", {}, {{"Group", named("Group", u"first")}, {"Group", named("Group", u"second")}}};
    return {"Pattern", {{"Name", std::move(name)}},
            {{"Pads", std::move(pads)}, {"Shapes", std::move(shapes)}, {"Groups", std::move(groups)}}};
}
RecordInit initial() { return {"Library", {}, {{"Pattern", pattern(u"A")}, {"Pattern", pattern(u"B")}}}; }

void identity_and_projections() {
    Document document(schema(), initial());
    auto pattern = document.root().child("Pattern");
    auto pads = pattern.child("Pads"), groups = pattern.child("Groups");
    auto first = pads.child("Pad", 0), second = pads.child("Pad", 1);
    auto group = groups.child("Group", 0);
    auto drawing = pattern.child("Shapes").child("Shape");
    check(drawing.has("Pad") && !drawing.target("Pad"), "optional association has an explicit null value");
    check(drawing.field_names() == std::vector<std::string_view>{"Name", "Pad", "Group", "PadId", "PadName"},
        "reflection includes primary relationships and live projections without absent selectors");
    check(drawing.field_names(true) == std::vector<std::string_view>{"Name", "Pad", "Group", "PadId", "PadName", "UnresolvedPadId", "UnresolvedPadName"},
        "reflection can include the optional selector declarations");
    check(drawing.integer("PadId") == -1 && drawing.text("PadName").empty(), "unassigned projections use declared fallbacks");
    drawing.set("Pad", first);
    drawing.set("Group", group);
    first.set("Group", group);
    check(drawing.target("Pad") == first && std::get<Record>(drawing.get("Pad")) == first, "reference get returns current target identity");
    check(first.incoming().size() == 1 && group.incoming().size() == 2, "reverse index contains only actual associations");
    check(drawing.integer("PadId") == 1 && first.integer("Id") == 1 && pads.integer("Size") == 2, "ordinal/count projections are calculated");
    second.move_to(pads, "Pad", 0);
    check(drawing.target("Pad") == first && drawing.integer("PadId") == 2 && first.integer("Id") == 2,
        "reordering changes derived indices while identity stays bound");
    first.set("Name", u"renamed");
    group.set("Name", u"renamed group");
    check(drawing.text("PadName") == u"renamed" && first.text("GroupName") == u"renamed group",
        "referenced text reads current names without duplicated values");
    rejects<std::invalid_argument>([&] { drawing.set("PadId", std::int64_t{1}); }, "calculated ordinal cannot be overwritten");
    rejects<std::invalid_argument>([&] { drawing.set("PadName", u"independent"); }, "calculated text cannot become a duplicate fact");
    drawing.remove("Pad");
    check(!drawing.target("Pad") && first.incoming().empty(), "clearing a reference updates the reverse index");
    drawing.set("Pad", second);
    document.validate();
}

void atomic_constraints() {
    const auto declarations = schema();
    Document document(declarations, initial());
    auto a = document.root().child("Pattern", 0), b = document.root().child("Pattern", 1);
    auto pad = a.child("Pads").child("Pad");
    auto drawing = a.child("Shapes").child("Shape");
    drawing.set("Pad", pad);
    rejects<ReferenceError>([&] { drawing.update({{"Name", u"changed"}, {"Pad", b.child("Pads").child("Pad")}}); }, "cross-pattern target rejected");
    check(drawing.text("Name") == u"drawing" && drawing.target("Pad") == pad, "invalid reference batch changes no scalar or association");
    rejects<ReferenceError>([&] { drawing.set("Pad", a.child("Groups").child("Group")); }, "wrong target type rejected");
    Document other(declarations, initial());
    rejects<std::out_of_range>([&] { drawing.set("Pad", other.root().child("Pattern").child("Pads").child("Pad")); }, "foreign document target rejected");
    auto another = a.child("Pads").child("Pad", 1);
    rejects<std::invalid_argument>([&] { drawing.update({{"Pad", another}, {"Name", 5.5}}); }, "late scalar validation rejects a prepared retarget");
    check(drawing.target("Pad") == pad && pad.incoming().size() == 1 && another.incoming().empty(), "failed row update leaves indexes unchanged");
    rejects<ReferenceError>([&] { drawing.move_to(b.child("Shapes"), "Shape"); }, "cross-scope source move rejected");
    rejects<ReferenceError>([&] { pad.move_to(b.child("Pads"), "Pad"); }, "cross-scope target move rejected");
    rejects<ReferenceError>([&] { pad.detach(); }, "used target cannot be detached");
    rejects<ReferenceError>([&] { drawing.detach(); }, "source cannot be detached across an external link");
    rejects<ReferenceError>([&] { pad.erase(); }, "used target cannot be deleted");
    check(drawing.parent() == a.child("Shapes") && pad.parent() == a.child("Pads"), "failed ownership edits leave both ends intact");
    document.validate();
    drawing.erase();
    check(pad.incoming().empty(), "deleting a source removes its outgoing reverse entries");
    pad.erase();
    document.validate();
}

void unresolved_data() {
    Document document(schema(), initial());
    auto pattern = document.root().child("Pattern");
    auto drawing = pattern.child("Shapes").child("Shape"), pad = pattern.child("Pads").child("Pad");
    drawing.set("Pad", pad);
    drawing.set("Pad", UnresolvedReference{{{"Index", std::int64_t{42}}, {"Name", u"missing"}}});
    check(pad.incoming().empty() && std::holds_alternative<UnresolvedReference>(drawing.get("Pad")), "unresolved selectors replace, rather than shadow, the old target");
    check(drawing.integer("PadId") == 42 && drawing.integer("UnresolvedPadId") == 42 && drawing.text("UnresolvedPadName") == u"missing",
        "unresolved projections expose the actual selectors");
    rejects<ReferenceError>([&] { (void)drawing.target("Pad"); }, "unresolved relationship has no invented identity");
    rejects<ReferenceError>([&] { (void)drawing.text("PadName"); }, "target property remains unavailable while unresolved");
    drawing.update({{"UnresolvedPadId", std::int64_t{99}}, {"UnresolvedPadName", u"other"}});
    check(drawing.integer("UnresolvedPadId") == 99 && drawing.text("UnresolvedPadName") == u"other", "selector edits merge into one association fact");
    rejects<std::invalid_argument>([&] { drawing.update({{"Pad", pad}, {"UnresolvedPadId", std::int64_t{2}}}); }, "contradictory association/selector edits rejected");
    check(drawing.integer("UnresolvedPadId") == 99, "contradictory edit leaves selectors intact");
    rejects<std::invalid_argument>([&] { drawing.set("Pad", UnresolvedReference{{{"Index", pad}}}); }, "unresolved selector cannot hide another relationship");
    rejects<std::invalid_argument>([&] { drawing.set("Pad", UnresolvedReference{{{"Index", std::numeric_limits<double>::infinity()}}}); }, "unresolved numeric facts must be finite");
    drawing.remove("UnresolvedPadName");
    check(!drawing.has("UnresolvedPadName") && drawing.integer("UnresolvedPadId") == 99, "optional selector removal preserves other selectors");
    drawing.set("Pad", pad);
    check(!drawing.has("UnresolvedPadId") && drawing.target("Pad") == pad && drawing.integer("PadId") == 1, "resolving removes obsolete selectors naturally");
    drawing.set("UnresolvedPadId", std::int64_t{7});
    drawing.remove("UnresolvedPadId");
    check(!drawing.target("Pad") && drawing.integer("PadId") == -1, "removing the last selector clears the association");
    document.validate();
}

void copying_and_lifetime() {
    Document document(schema(), initial());
    auto a = document.root().child("Pattern");
    auto drawing = a.child("Shapes").child("Shape"), pad = a.child("Pads").child("Pad");
    drawing.set("Pad", pad);
    pad.set("Group", a.child("Groups").child("Group"));
    const auto before = document.memory().records;
    rejects<ReferenceError>([&] { (void)drawing.clone(); }, "detached clone cannot silently lose external associations");
    check(document.memory().records == before && pad.incoming().size() == 1, "rejected detached clone releases its new data");
    auto copied = drawing.copy_to(a.child("Shapes"), "Shape");
    check(copied != drawing && copied.target("Pad") == pad && pad.incoming().size() == 2, "attached copy keeps valid external targets");
    auto pattern_copy = a.clone();
    auto copied_pad = pattern_copy.child("Pads").child("Pad");
    check(pattern_copy.child("Shapes").child("Shape").target("Pad") == copied_pad && copied_pad != pad,
        "subtree clone remaps internal targets");
    auto copied_group = pattern_copy.child("Groups").child("Group");
    check(copied_pad.target("Group") == copied_group, "clone remaps every internal reference role");
    copied_pad.set("Name", u"copy only");
    check(pad.text("Name") == u"one", "cloned target facts are independent");
    pattern_copy = {};
    check(copied_pad.parent().has_value() && copied_pad.target("Group") == copied_group, "retained views keep referenced ownership intact");
    copied_group = {}; copied_pad = {};
    check(document.memory().records == before + 1, "last detached views release the complete cloned graph");
    auto independent = document.clone();
    auto independent_a = independent.root().child("Pattern");
    auto independent_pad = independent_a.child("Pads").child("Pad");
    check(independent_a.child("Shapes").child("Shape").target("Pad") == independent_pad && independent_pad != pad,
        "whole document clone remaps references into a separate store");
    independent_pad.set("Name", u"independent");
    check(drawing.text("PadName") == u"one", "whole document clone shares no mutable target facts");
    document.validate(); independent.validate();

    const auto population = document.memory().records;
    auto self = document.create({"Bare", {{"Name", u"self"}}, {}});
    self.set("Next", self);
    check(self.target("Next") == self, "identity cycles without computed cycles are valid data");
    self = {};
    check(document.memory().records == population, "detached reference cycle does not retain its store or records");
    document.validate();
}

void computed_cycles() {
    const auto declared = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Node", {"Node"}, 0, std::nullopt}}},
        {"Node", {}, {}, {{"Next", {"Node"}, {}}}, {
            {"Label", Calculation::reference_property, "Next", "Label", 0, u"end"}}},
    });
    Document document(declared, {"Root", {}, {{"Node", {"Node", {}, {}}}, {"Node", {"Node", {}, {}}}}});
    auto a = document.root().child("Node", 0), b = document.root().child("Node", 1);
    a.set("Next", b);
    check(a.text("Label") == u"end", "computed chains evaluate their terminal fallback");
    rejects<ReferenceError>([&] { b.set("Next", a); }, "computed property cycle rejected before commit");
    check(!b.target("Next") && a.target("Next") == b && b.incoming().size() == 1 && a.incoming().empty(),
        "cycle rejection preserves both primary links and reverse index");
    rejects<ReferenceError>([&] { a.set("Next", a); }, "computed self-cycle rejected");
    document.validate();
}
void required_and_construction() {
    const auto declarations = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Root", {}, {{"Target", {"Target"}, 0, std::nullopt}, {"Source", {"Source"}, 0, std::nullopt}}},
        {"Target", {}, {}},
        {"Source", {}, {}, {{"Target", {"Target"}, {}, true}}, {
            {"MissingKey", Calculation::reference_selector, "Target", "Key"}}},
    });
    const RecordInit unavailable{"Source", {{"Target", UnresolvedReference{{{"Key", std::int64_t{7}}}}}}, {}};
    Document document(declarations, {"Root", {}, {{"Target", {"Target", {}, {}}}, {"Source", unavailable}}});
    auto source = document.root().child("Source"), target = document.root().child("Target");
    check(source.integer("MissingKey") == 7, "required association can retain an explicit unresolved selection");
    rejects<ReferenceError>([&] { source.remove("Target"); }, "required association cannot be cleared");
    rejects<ReferenceError>([&] { source.remove("MissingKey"); }, "last required selector cannot be discarded");
    check(source.integer("MissingKey") == 7, "failed required selector removal is atomic");
    source.set("Target", target);
    check(source.target("Target") == target && !source.has("MissingKey"), "required association resolves without selector history");
    const auto population = document.memory().records;
    rejects<ReferenceError>([&] { (void)document.create({"Source", {{"Target", target}}, {}}); },
        "detached initialization cannot introduce a cross-tree reference");
    rejects<std::invalid_argument>([&] { (void)document.create({"Source", {}, {}}); }, "required reference must be initialized");
    check(document.memory().records == population && target.incoming().size() == 1,
        "failed initialization leaves existing facts and reverse users intact");
    document.validate();
    rejects<std::invalid_argument>([] {
        Schema invalid({{"A", {}, {}, {}, {{"Bad", static_cast<Calculation>(100)}}}});
    }, "unknown calculation rejected at schema construction");
    rejects<std::invalid_argument>([&] {
        Schema invalid({{"A", {}, {}, {}, {{"Bad", Calculation::ordinal, {}, {}, 0, target}}}});
    }, "declarations cannot retain private document relationships as fallbacks");
}
}
int main() {
    try {
        identity_and_projections(); atomic_constraints(); unresolved_data(); copying_and_lifetime(); computed_cycles(); required_and_construction();
        std::cout << checks << " reference checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "reference check failed: " << error.what() << '\n';
        return 1;
    }
}
