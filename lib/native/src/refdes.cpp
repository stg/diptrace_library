#include <diptrace/detail/design_refdes.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace diptrace {
namespace {

bool digit(char16_t value) { return value >= u'0' && value <= u'9'; }

std::u16string_view significant(std::u16string_view value) {
    while (!value.empty() && value.front() == u'0') value.remove_prefix(1);
    return value;
}

struct Parts {
    std::u16string_view prefix, number;
    bool operator==(const Parts&) const = default;
};

Parts split(std::u16string_view reference) {
    if (reference.empty()) throw std::invalid_argument("RefDes is empty or unassigned");
    if (reference.find(u' ') != std::u16string_view::npos)
        throw std::invalid_argument("RefDes cannot contain ordinary spaces");
    auto end = reference.size();
    while (end && digit(reference[end - 1])) --end;
    return {reference.substr(0, end), significant(reference.substr(end))};
}

std::u16string complete(std::u16string_view prefix, std::u16string_view number) {
    auto result = std::u16string(prefix);
    result.append(number.empty() ? std::u16string_view{u"0"} : number);
    return result;
}

bool number_less(std::u16string_view first, std::u16string_view second) {
    return first.size() != second.size() ? first.size() < second.size() : first < second;
}

// Within the algorithms, an empty count represents zero. All other counts
// are ASCII digits starting at the most significant nonzero digit.
bool step(std::u16string& digits, bool forward) {
    if (forward) {
        for (auto item = digits.rbegin(); item != digits.rend(); ++item) {
            if (*item != u'9') { ++*item; return true; }
            *item = u'0';
        }
        digits.insert(digits.begin(), u'1');
        return true;
    }
    if (digits.empty()) return false;
    auto at = digits.size();
    while (digits[--at] == u'0') digits[at] = u'9';
    --digits[at];
    if (digits.front() == u'0') digits.erase(0, 1);
    return true;
}

} // namespace

RefDesKey split_refdes(std::u16string_view reference) {
    const auto key = split(reference);
    return {std::u16string(key.prefix), complete({}, key.number)};
}

struct RefDesFamily::Entry {
    Record record;
    std::u16string name;
    std::size_t digits_at;

    std::u16string_view number() const { return std::u16string_view(name).substr(digits_at); }
    static bool order(const Entry& first, const Entry& second) {
        if (first.number() == second.number()) return first.name < second.name;
        return number_less(first.number(), second.number());
    }
};

RefDesFamily::RefDesFamily(std::u16string prefix, Record collection, std::string kind, Occupies occupies)
    : prefix_(std::move(prefix)), collection_(std::move(collection)), kind_(std::move(kind)), occupies_(occupies) {
    if (prefix_.find(u' ') != std::u16string::npos)
        throw std::invalid_argument("RefDes prefix cannot contain ordinary spaces");
    if (!prefix_.empty() && digit(prefix_.back()))
        throw std::invalid_argument("RefDes prefix cannot end with a digit");
    if (!collection_.valid()) throw std::invalid_argument("RefDes family requires a source collection");
}

std::vector<RefDesFamily::Entry> RefDesFamily::entries(std::optional<std::u16string_view> number) const {
    std::vector<Entry> result;
    auto siblings = collection_.children(kind_);
    for (auto& row : siblings) {
        if (occupies_ && !occupies_(row)) continue;
        if (!row.has("RefDes")) continue;
        auto name = row.text("RefDes");
        if (name.empty()) continue;
        const auto key = split(name);
        if (key.prefix != prefix_ || (number && key.number != *number)) continue;
        const auto digits_at = name.size() - key.number.size();
        result.push_back({std::move(row), std::move(name), digits_at});
    }
    return result;
}

std::vector<Record> RefDesFamily::matches(std::optional<std::u16string_view> reference) const {
    std::optional<std::u16string_view> number;
    if (reference) {
        const auto key = split(*reference);
        if (key.prefix != prefix_) return {};
        number = key.number;
    }
    auto found = entries(number);
    std::stable_sort(found.begin(), found.end(), Entry::order);
    std::vector<Record> result;
    result.reserve(found.size());
    for (auto& entry : found) result.push_back(std::move(entry.record));
    return result;
}

std::vector<std::u16string> RefDesFamily::designators() const {
    auto found = entries();
    std::sort(found.begin(), found.end(), Entry::order);
    std::vector<std::u16string> result;
    result.reserve(found.size());
    for (auto& entry : found) if (result.empty() || entry.name != result.back())
        result.push_back(std::move(entry.name));
    return result;
}

bool RefDesFamily::contains(std::u16string_view reference) const {
    Parts key;
    try { key = split(reference); }
    catch (const std::invalid_argument&) { return false; }
    return key.prefix == prefix_ && !entries(key.number).empty();
}

std::optional<std::u16string> RefDesFamily::first() const {
    const auto found = entries();
    if (found.empty()) return {};
    return std::min_element(found.begin(), found.end(), Entry::order)->name;
}

std::optional<std::u16string> RefDesFamily::last() const {
    const auto found = entries();
    if (found.empty()) return {};
    return std::max_element(found.begin(), found.end(), Entry::order)->name;
}

std::u16string RefDesFamily::first_free(std::int64_t start) const {
    if (start < 0) throw std::invalid_argument("RefDes counter must be nonnegative");
    const auto decimal = std::to_string(start);
    return first_free(std::u16string(decimal.begin(), decimal.end()));
}

std::u16string RefDesFamily::first_free(std::u16string_view start) const {
    if (start.empty() || !std::all_of(start.begin(), start.end(), digit))
        throw std::invalid_argument("RefDes counter must contain decimal digits");
    return available(std::u16string(significant(start)), true).value();
}

std::optional<std::u16string> RefDesFamily::available(std::u16string number, bool forward) const {
    const auto found = entries();
    std::unordered_set<std::u16string_view> occupied;
    occupied.reserve(found.size());
    for (const auto& entry : found) occupied.insert(entry.number());
    while (occupied.contains(number))
        if (!step(number, forward)) return {};
    return complete(prefix_, number);
}

std::optional<std::u16string> RefDesFamily::adjacent(std::u16string_view reference, RefDesMode mode, bool forward) const {
    const auto key = split(reference);
    if (key.prefix != prefix_) throw std::invalid_argument("RefDes does not belong to this family");

    if (mode == RefDesMode::existing) {
        const auto found = entries();
        const Entry* nearest = nullptr;
        for (const auto& entry : found) {
            const bool eligible = forward ? number_less(key.number, entry.number()) : number_less(entry.number(), key.number);
            if (eligible && (!nearest || (forward ? Entry::order(entry, *nearest) : Entry::order(*nearest, entry))))
                nearest = &entry;
        }
        return nearest ? std::optional{nearest->name} : std::nullopt;
    }
    if (mode != RefDesMode::number && mode != RefDesMode::free)
        throw std::invalid_argument("unknown RefDes step mode");
    auto number = std::u16string(key.number);
    if (!step(number, forward)) return {};
    if (mode == RefDesMode::free) return available(std::move(number), forward);
    return complete(prefix_, number);
}

std::optional<std::u16string> RefDesFamily::next(std::u16string_view reference, RefDesMode mode) const {
    return adjacent(reference, mode, true);
}

std::optional<std::u16string> RefDesFamily::previous(std::u16string_view reference, RefDesMode mode) const {
    return adjacent(reference, mode, false);
}

} // namespace diptrace

namespace diptrace::detail {
namespace {

std::optional<Parts> authored_key(std::u16string_view name) {
    if (name.empty() || name.find(u' ') != std::u16string_view::npos) return {};
    return split(name);
}

void validate(const ValidationView& view, const Record& row, bool schematic,
              std::string_view design_kind, std::string_view row_kind) {
    if (view.kind(row) != row_kind || !view.boolean(row, "Enabled")
            || (schematic && view.integer(row, "PartType") != 0)) return;

    const auto collection = view.parent(row);
    if (!collection || view.kind(*collection) != "Components") return;
    const auto design = view.parent(*collection);
    if (!design || view.kind(*design) != design_kind) return;
    const auto root = view.parent(*design);
    if (!root || view.parent(*root)) return;

    if (!view.has(row, "RefDes")) return;
    const auto name = std::get<std::u16string>(view.get(row, "RefDes"));
    if (name.empty()) return;
    const bool was_placed = row.parent() == collection && row.kind() == row_kind
        && (schematic ? schematic_refdes_member(row) : pcb_refdes_member(row));
    const auto previous = was_placed && row.has("RefDes") ? row.text("RefDes") : std::u16string{};
    // Bulk import and ordinary validation can observe an existing collision.
    // An edit is only checked when it changes this row's occupancy or name.
    if (was_placed && name == previous && collection->parent() == design) return;

    const auto candidate = split(name);
    const auto before = authored_key(previous);
    for (const auto& sibling : view.children(*collection, row_kind)) {
        if (sibling == row || !view.boolean(sibling, "Enabled") || !view.has(sibling, "RefDes")
                || (schematic && view.integer(sibling, "PartType") != 0)) continue;
        const auto other = std::get<std::u16string>(view.get(sibling, "RefDes"));
        if (authored_key(other) != candidate) continue;
        // A schematic component can have several parts under one spelling.
        if (schematic && other == name && (!was_placed || authored_key(sibling.text("RefDes")) == before))
            continue;
        throw std::invalid_argument("RefDes " + unicode::to_utf8(name)
            + " is already occupied by " + unicode::to_utf8(other));
    }
}

} // namespace

bool schematic_refdes_member(const Record& part) {
    return part.boolean("Enabled") && part.integer("PartType") == 0;
}

bool pcb_refdes_member(const Record& component) {
    return component.boolean("Enabled");
}

void validate_schematic_refdes(const ValidationView& view, const Record& part) {
    validate(view, part, true, "Schematic", "Part");
}

void validate_pcb_refdes(const ValidationView& view, const Record& component) {
    validate(view, component, false, "Board", "Component");
}

} // namespace diptrace::detail
