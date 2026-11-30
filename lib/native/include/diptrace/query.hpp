#pragma once

#include <diptrace/units.hpp>
#include <diptrace/value.hpp>

namespace diptrace {

enum class Comparison { equal, not_equal, less, less_equal, greater, greater_equal, present, absent };

struct Criterion {
    std::string field;
    Comparison comparison = Comparison::equal;
    Value value = {}; // Ignored for present and absent.
};

// Relative paths start at the supplied record. A leading slash starts at its
// ownership root. "/" selects that root; "//" between steps includes all
// descendant depths. A step is a child kind or "*", optionally followed by
// a one-based ordinal or a named equality predicate, such as Net[Name="GND"].
// Each step preserves ownership order and returns unique identities.
// Final criteria combine with AND. An absent field only matches absent.
// Ordering comparisons apply to integers and reals. Selecting length units
// compares measured fields in those units, including in path predicates.
[[nodiscard]] std::vector<Record> select(const Record&, std::string_view path,
                                          std::span<const Criterion> where = {},
                                          std::optional<LengthUnit> units = {});
[[nodiscard]] Record one(const Record&, std::string_view path, std::span<const Criterion> where = {},
                         std::optional<LengthUnit> units = {});
// Empty kind selects all child kinds. Recursive results use ownership preorder.
[[nodiscard]] std::vector<Record> find_all(const Record&, std::string_view kind = {}, bool recursive = false,
                                           std::span<const Criterion> where = {},
                                           std::optional<LengthUnit> units = {});

} // namespace diptrace
