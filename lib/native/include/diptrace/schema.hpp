#pragma once

#include <diptrace/value.hpp>

#include <optional>

namespace diptrace {

enum class FieldKind { boolean, integer, number, text, reference, integer_or_text, tuple, integer_or_reference };
enum class UnitCondition { always, nonnegative };

// Shared immutable field declarations, not data repeated on every record.
// Defaults describe construction choices; they never imply stored presence.
struct FieldDefinition {
    std::string name;
    FieldKind kind;
    bool required = false;
    bool nullable = false;
    std::vector<FieldDefinition> members{};
    std::optional<FieldKind> item_kind{};
    std::optional<std::uint32_t> length{};
    std::vector<Value> choices{};
    std::optional<Value> default_value{};
    std::string unit{};
    std::vector<Value> unit_sentinels{};
    UnitCondition unit_condition = UnitCondition::always;
    std::string description{};
    // A required nullable integer may represent either a literal or the
    // record's current ordinal. The latter uses the packed null state.
    bool ordinal_on_null = false;
};

} // namespace diptrace
