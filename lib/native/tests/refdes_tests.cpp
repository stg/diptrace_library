#include <diptrace/detail/design_refdes.hpp>

#include <iostream>
#include <stdexcept>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<typename Action>
void rejects(Action action) {
    try { action(); }
    catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("RefDes operation unexpectedly succeeded");
}

RecordInit component(std::u16string name, bool enabled = true, std::int64_t part_type = 0) {
    return {"Placed", {{"RefDes", std::move(name)}, {"Enabled", enabled}, {"PartType", part_type}, {"Value", u""}}, {}};
}

Document design(bool schematic, std::vector<ChildInit> parts = {}) {
    const std::string owner = schematic ? "Schematic" : "Board";
    const std::string kind = schematic ? "Part" : "Component";
    auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Design", {}, {{owner, {owner}, 1, 1}}, {}, {}},
        {owner, {}, {{"Components", {"Components"}, 1, 1}}, {}, {}},
        {"Components", {}, {{kind, {"Placed"}, 0, std::nullopt}}, {}, {}},
        {"Placed", {{"RefDes", FieldKind::text, true}, {"Enabled", FieldKind::boolean, true},
            {"PartType", FieldKind::integer, true}, {"Value", FieldKind::text, true}}, {}, {}, {},
            schematic ? detail::validate_schematic_refdes : detail::validate_pcb_refdes}
    });
    return Document(std::move(schema), {"Design", {}, {{owner, {owner, {}, {
        {"Components", {"Components", {}, std::move(parts)}}}}}}});
}

void split_keys() {
    require(split_refdes(u"R003") == RefDesKey{u"R", u"3"}, "padding belongs only to authored spelling");
    require(split_refdes(u"R") == split_refdes(u"R000"), "an absent counter occupies zero");
    require(split_refdes(u"R1-XL09") == RefDesKey{u"R1-XL", u"9"}, "internal digits belong to the prefix");
    require(split_refdes(u"D13_003") == RefDesKey{u"D13_", u"3"}, "a hierarchy suffix is an ordinary counter");
    require(split_refdes(u"\u03a9-42") == RefDesKey{u"\u03a9-", u"42"}, "literal Unicode and punctuation");
    require(split_refdes(u"R\u0663") == RefDesKey{u"R\u0663", u"0"}, "only trailing ASCII digits form the counter");
    require(split_refdes(u"0003") == RefDesKey{u"", u"3"}, "a numeric-only designator has an empty prefix");
    rejects([] { (void)split_refdes(u""); });
    rejects([] { (void)split_refdes(u"R 3"); });
}

void live_family() {
    auto document = design(true);
    const auto components = document.root().child("Schematic").child("Components");
    const auto add = [&](std::u16string name, bool enabled = true, std::int64_t type = 0) {
        auto row = document.create(component(std::move(name), enabled, type));
        auto owner = components;
        owner.append("Part", row);
        return row;
    };
    auto lower = add(u"R02");
    auto upper = add(u"R10");
    auto second = add(u"R02");
    add(u"");
    add(u"r1");
    auto disabled = add(u"R1", false);
    add(u"R3", true, 2);
    add(u"R1-X2");
    RefDesFamily family(u"R", components, "Part", detail::schematic_refdes_member);
    require(family.matches() == std::vector<Record>{lower, second, upper}, "matches preserve multipart identities and kind selection");
    require(family.matches(u"R2") == std::vector<Record>{lower, second}, "matching uses numeric identity");
    rejects([&] { (void)add(u"R2"); });
    require(family.matches(u"R2") == std::vector<Record>{lower, second}, "an alternate spelling cannot be attached to an occupied schematic counter");
    require(family.designators() == std::vector<std::u16string>{u"R02", u"R10"}, "designators deduplicate only identical spellings");
    require(!family.contains(u"R1-X2") && family.contains(u"R002") && !family.contains(u"R 2"), "contains uses exact scopes and counter equivalence");
    require(family.first() == u"R02" && family.last() == u"R10" && family.first_free() == u"R1", "number ordering and first available name");
    require(family.next(u"R2", RefDesMode::existing) == u"R10" && family.previous(u"R10", RefDesMode::existing) == u"R02", "existing mode skips empty slots");
    require(family.next(u"R1", RefDesMode::number) == u"R2" && family.next(u"R1", RefDesMode::free) == u"R3", "step and next-free are distinct");
    require(!family.previous(u"R", RefDesMode::number) && family.previous(u"R1", RefDesMode::number) == u"R0", "can reach zero and never underflow");
    rejects([&] { (void)family.next(u"R1-X2", RefDesMode::number); });
    rejects([&] { (void)family.first_free(-1); });
    rejects([&] { (void)family.first_free(u"1e2"); });
    rejects([&] { (void)RefDesFamily(u"R1", components, "Part"); });
    upper.set("RefDes", u"R3");
    second.detach();
    disabled.set("Enabled", true);
    require(family.matches() == std::vector<Record>{disabled, lower, upper} && family.first_free() == u"R4",
        "live queries follow rename, detach and enabling");
    rejects([&] { upper.update({{"RefDes", u"R2"}, {"Value", u"Uncommitted"}}); });
    require(upper.text("RefDes") == u"R3" && upper.text("Value").empty(), "collision rolls back the entire named edit");
    lower.set("RefDes", u"R2");
    require(family.first_free(0) == u"R0", "spelling-only change is allowed for one record");
    document.validate();
}

void large_counters() {
    const auto large = std::u16string(30, u'9');
    const auto next = u"1" + std::u16string(30, u'0');
    const auto document = design(true, {{"Part", component(u"X")}, {"Part", component(u"X" + large)}});
    const auto components = document.root().child("Schematic").child("Components");
    const RefDesFamily family(u"X", components, "Part");
    require(family.first() == u"X" && family.contains(u"X000") && family.first_free(0) == u"X1", "bare name occupies the zero slot");
    require(family.first_free(large) == u"X" + next && family.next(u"X" + large, RefDesMode::number) == u"X" + next,
        "increments beyond a fixed-width counter");
    require(family.previous(u"X" + next, RefDesMode::number) == u"X" + large, "borrows through an arbitrary-size counter");
    require(!family.previous(u"X1", RefDesMode::free), "previous-free stops after an occupied zero");
}

void pcb_editing() {
    auto document = design(false, {{"Component", component(u"D13_3")}, {"Component", component(u"D13_003")},
                                   {"Component", component(u"D13_2", false)}});
    auto components = document.root().child("Board").child("Components");
    auto duplicate = components.child("Component", 1);
    auto disabled = components.child("Component", 2);
    const RefDesFamily family(u"D13_", components, "Component", detail::pcb_refdes_member);
    require(family.matches(u"D13_3").size() == 2, "existing duplicates remain independently visible");
    duplicate.set("Value", u"Kept");
    duplicate.set("RefDes", u"D13_003");
    document.validate();
    const auto cloned = document.clone();
    const RefDesFamily duplicates(u"D13_", cloned.root().child("Board").child("Components"),
                                  "Component", detail::pcb_refdes_member);
    require(duplicates.matches(u"D13_3").size() == 2, "cloning preserves existing duplicate identities");
    rejects([&] { duplicate.set("RefDes", u"D13_0003"); });
    duplicate.set("RefDes", u"D13_4");
    disabled.set("RefDes", u"D13_04");
    rejects([&] { disabled.set("Enabled", true); });
    require(!disabled.boolean("Enabled"), "adding a collision by enabling is atomic");
    auto attached = document.create(component(u"D13_4"));
    rejects([&] { components.append("Component", attached); });
    require(!attached.parent() && components.child_count("Component") == 3, "PCB does not attach a duplicate literal name");
}
}

int main() {
    try {
        split_keys();
        live_family();
        large_counters();
        pcb_editing();
        std::cout << "Reference designator numbering and occupancy checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
