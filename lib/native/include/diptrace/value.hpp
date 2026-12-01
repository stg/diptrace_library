#pragma once

#include <diptrace/record.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace diptrace {

struct Null { friend bool operator==(Null, Null) = default; };
struct NamedValue;
class Value;
using Tuple = std::vector<Value>;

// Meaningful selectors for a target which cannot currently be resolved, for
// example a missing public key/name. No source bytes or historical resolved
// indices accompany a resolved relationship.
struct UnresolvedReference {
    std::vector<NamedValue> selector;
    friend bool operator==(const UnresolvedReference&, const UnresolvedReference&);
};
using ValueStorage = std::variant<Null, bool, std::int64_t, double, std::u16string,
                                  Record, UnresolvedReference, Tuple>;

// Independently owned operation values. Native model rows store primitive
// payloads directly; this is the convenient boundary/reflection representation.
// Construct the active alternative before its containing variant is live, so a
// failed allocating copy never leaves a partly constructed value to unwind.
class Value : public ValueStorage {
public:
    using ValueStorage::ValueStorage;
    Value() = default;
    Value(const Value& other);
    Value(Value&&) noexcept = default;
    Value& operator=(Value&&) noexcept = default;
    Value& operator=(const Value& other);
    Value(const char16_t* text);
    Value(std::u16string_view text);
    // Prevent a narrow string literal from silently selecting bool. Text
    // encoding conversion is explicit; UTF16 code units are preserved here.
    Value(const char*) = delete;

private:
    static ValueStorage copy(const Value& source);
};

struct NamedValue {
    std::string name;
    Value value;
    friend bool operator==(const NamedValue&, const NamedValue&);
};

// Constructing the variant can instantiate destruction of a reference selector.
// NamedValue must be complete by then.
inline Value::Value(const char16_t* text) : ValueStorage(std::u16string(text)) {}
inline Value::Value(std::u16string_view text) : ValueStorage(std::u16string(text)) {}

namespace detail {
// Conservative owned capacity estimates; inline string space may be included
// twice. Referenced stores are not counted as owned payloads of a Value.
std::size_t dynamic_capacity(const Value&) noexcept;
std::size_t selector_capacity(const UnresolvedReference&) noexcept;
void validate_plain_value(const Value&);
}

} // namespace diptrace
