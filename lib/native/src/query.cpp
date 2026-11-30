#include <diptrace/query.hpp>

#include <diptrace/detail/record_hash.hpp>
#include <diptrace/unicode.hpp>
#include <diptrace/unit_view.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <compare>
#include <stdexcept>
#include <unordered_set>

namespace diptrace {
namespace {

struct Step {
    std::string_view kind;
    bool recursive;
    std::optional<std::size_t> ordinal = {};
    std::optional<Criterion> condition = {};
};

bool take(std::string_view& input, char c) {
    if (!input.starts_with(c)) return false;
    input.remove_prefix(1);
    return true;
}

bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool digit(char c) { return c >= '0' && c <= '9'; }

std::string_view name(std::string_view& input) {
    if (input.empty() || !letter(input.front())) throw std::invalid_argument("expected a named selector field or child kind");
    const auto end = std::ranges::find_if_not(input, [](char c) { return letter(c) || digit(c) || c == '-' || c == '.'; });
    const auto length = static_cast<std::size_t>(end - input.begin());
    const auto result = input.substr(0, length);
    input.remove_prefix(length);
    return result;
}

constexpr std::string_view whitespace = " \t\r\n";
void skip_space(std::string_view& input) {
    input.remove_prefix(std::min(input.find_first_not_of(whitespace), input.size()));
}

Value literal(std::string_view& input) {
    skip_space(input);
    if (input.starts_with('"') || input.starts_with('\'')) {
        const char quote = input.front();
        input.remove_prefix(1);
        std::string text;
        for (auto end = input.find(quote); end != input.npos; end = input.find(quote)) {
            text.append(input.substr(0, end));
            input.remove_prefix(end + 1);
            if (!take(input, quote)) return unicode::from_utf8(text);
            text.push_back(quote);
        }
        throw std::invalid_argument("unterminated quoted selector value");
    }
    const auto end = input.find(']');
    if (end == input.npos) throw std::invalid_argument("unterminated selector predicate");
    auto token = input.substr(0, end);
    input.remove_prefix(end);
    const auto last = token.find_last_not_of(whitespace);
    token = last == token.npos ? std::string_view{} : token.substr(0, last + 1);
    std::string lower(token);
    for (char& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (lower == "true") return true;
    if (lower == "false") return false;
    if (take(token, '+') && token.starts_with('-')) token = {};
    if (!token.empty()) {
        const auto first = token.data();
        const auto stop = first + token.size();
        std::int64_t integer;
        const auto i = std::from_chars(first, stop, integer);
        if (i.ec == std::errc{} && i.ptr == stop) return integer;
        // Do not interpret an out-of-range integer literal as a rounded float.
        if (i.ec != std::errc::result_out_of_range || i.ptr != stop) {
            double real;
            const auto r = std::from_chars(first, stop, real);
            if (r.ec == std::errc{} && r.ptr == stop && std::isfinite(real)) return real;
        }
    }
    throw std::invalid_argument("selector value must be quoted text, a boolean, or a finite number in range");
}

std::vector<Step> steps(std::string_view path) {
    if (path.empty()) throw std::invalid_argument("selector cannot be empty");
    std::vector<Step> result;
    do {
        const bool recursive = take(path, '/') && take(path, '/');
        Step step{take(path, '*') ? std::string_view{} : name(path), recursive};
        if (take(path, '[')) {
            if (!path.empty() && digit(path.front())) {
                std::size_t ordinal;
                const auto last = path.data() + path.size();
                const auto index = std::from_chars(path.data(), last, ordinal);
                if (index.ec != std::errc{} || ordinal == 0)
                    throw std::invalid_argument("selector ordinal must be one-based and in range");
                path.remove_prefix(static_cast<std::size_t>(index.ptr - path.data()));
                step.ordinal = ordinal - 1;
            } else {
                const std::string field(name(path));
                skip_space(path);
                if (!take(path, '=')) throw std::invalid_argument("expected '=' after selector field");
                step.condition.emplace(Criterion{field, Comparison::equal, literal(path)});
                skip_space(path);
            }
            if (!take(path, ']')) throw std::invalid_argument("expected ']' after selector predicate");
        }
        result.push_back(std::move(step));
        if (!path.empty() && !path.starts_with('/')) throw std::invalid_argument("expected '/' between selector steps");
    } while (!path.empty());
    return result;
}

std::partial_ordering compare_numbers(std::int64_t integer, double real) {
    if (std::isnan(real)) return std::partial_ordering::unordered;
    if (real >= 0x1p63) return std::partial_ordering::less;
    if (real < -0x1p63) return std::partial_ordering::greater;
    const auto whole = static_cast<std::int64_t>(real);
    if (const auto order = integer <=> whole; order != 0) return order;
    return static_cast<double>(whole) <=> real;
}

std::partial_ordering order(const Value& actual, const Value& expected) {
    if (const auto* integer = std::get_if<std::int64_t>(&actual)) {
        if (const auto* other = std::get_if<std::int64_t>(&expected)) return *integer <=> *other;
        if (const auto* real = std::get_if<double>(&expected)) return compare_numbers(*integer, *real);
    }
    if (const auto* real = std::get_if<double>(&actual)) {
        if (const auto* other = std::get_if<double>(&expected)) return *real <=> *other;
        if (const auto* integer = std::get_if<std::int64_t>(&expected)) return 0 <=> compare_numbers(*integer, *real);
    }
    if (static_cast<const ValueStorage&>(actual) == static_cast<const ValueStorage&>(expected))
        return std::partial_ordering::equivalent;
    return std::partial_ordering::unordered;
}

bool matches(const Record& record, const Criterion& criterion, std::optional<LengthUnit> units) {
    const bool has_field = record.has(criterion.field);
    using enum Comparison;
    if (criterion.comparison == present) return has_field;
    if (criterion.comparison == absent) return !has_field;
    if (!has_field) return false;
    const auto actual = units ? UnitRecord{record, *units}.get(criterion.field) : record.get(criterion.field);
    const auto comparison = order(actual, criterion.value);
    if (criterion.comparison == equal) return comparison == 0;
    if (criterion.comparison == not_equal) return comparison != 0;
    const auto numeric = [](const Value& value) {
        return std::holds_alternative<std::int64_t>(value) || std::holds_alternative<double>(value);
    };
    if (!numeric(actual) || !numeric(criterion.value)) return false;
    switch (criterion.comparison) {
    case less: return comparison < 0;
    case less_equal: return comparison <= 0;
    case greater: return comparison > 0;
    case greater_equal: return comparison >= 0;
    default: throw std::invalid_argument("unknown selector comparison");
    }
}

bool matches(const Record& record, std::span<const Criterion> criteria, std::optional<LengthUnit> units) {
    return std::ranges::all_of(criteria, [&](const auto& criterion) { return matches(record, criterion, units); });
}

// Visit matching child kinds in preorder. A false visitor result ends this
// traversal immediately, including an ordinal lookup in a deep subtree.
template<class Visitor>
void visit(const Record& owner, std::string_view kind, bool recursive, Visitor accept) {
    if (!recursive) {
        for (auto& child : owner.children(kind))
            if (!accept(std::move(child))) return;
        return;
    }
    auto walk = owner.walk();
    while (auto candidate = walk.next())
        if ((kind.empty() || candidate->kind() == kind) && !accept(std::move(*candidate))) return;
}

} // namespace

std::vector<Record> select(const Record& start, std::string_view path, std::span<const Criterion> where,
                           std::optional<LengthUnit> units) {
    if (!start.valid()) throw std::invalid_argument("cannot select from an invalid record");
    Record root = start;
    if (path.starts_with('/'))
        while (auto parent = root.parent()) root = std::move(*parent);
    std::vector<Record> current{root};
    if (path != "/") for (const auto& step : steps(path)) {
        std::vector<Record> next;
        std::unordered_set<Record, detail::RecordHash> seen;
        const bool overlaps = step.recursive && current.size() > 1;
        for (const auto& owner : current) {
            if (step.ordinal && !step.recursive) {
                if (*step.ordinal < owner.child_count(step.kind)) next.push_back(owner.child(step.kind, *step.ordinal));
                continue;
            }
            std::size_t ordinal = 0;
            visit(owner, step.kind, step.recursive, [&](Record candidate) {
                if (step.ordinal && ordinal++ != *step.ordinal) return true;
                if ((!step.condition || matches(candidate, *step.condition, units)) && (!overlaps || seen.insert(candidate).second))
                    next.push_back(std::move(candidate));
                return !step.ordinal;
            });
        }
        current = std::move(next);
    }
    if (!where.empty()) std::erase_if(current, [&](const auto& record) { return !matches(record, where, units); });
    return current;
}

Record one(const Record& owner, std::string_view path, std::span<const Criterion> where, std::optional<LengthUnit> units) {
    auto selected = select(owner, path, where, units);
    if (selected.size() != 1) throw std::out_of_range("expected exactly one record for selector " + std::string(path) +
        ", found " + std::to_string(selected.size()));
    return std::move(selected.front());
}

std::vector<Record> find_all(const Record& owner, std::string_view kind, bool recursive, std::span<const Criterion> where,
                             std::optional<LengthUnit> units) {
    if (!recursive && where.empty()) return owner.children(kind);
    std::vector<Record> result;
    visit(owner, kind, recursive, [&](Record candidate) {
        if (matches(candidate, where, units)) result.push_back(std::move(candidate));
        return true;
    });
    return result;
}

} // namespace diptrace
