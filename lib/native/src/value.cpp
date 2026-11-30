#include <diptrace/value.hpp>

#include <cmath>
#include <stdexcept>

namespace diptrace {
ValueStorage Value::copy(const Value& source) {
    return std::visit([](const auto& item) -> ValueStorage { return ValueStorage{item}; },
                      static_cast<const ValueStorage&>(source));
}
Value::Value(const Value& other) : ValueStorage(copy(other)) {}
Value& Value::operator=(const Value& other) {
    if (this != &other) ValueStorage::operator=(copy(other));
    return *this;
}
bool operator==(const NamedValue& a, const NamedValue& b) {
    return a.name == b.name && static_cast<const ValueStorage&>(a.value) == static_cast<const ValueStorage&>(b.value);
}
bool operator==(const UnresolvedReference& a, const UnresolvedReference& b) { return a.selector == b.selector; }
namespace detail {
void validate_plain_value(const Value& value) {
    std::vector<const Value*> pending{&value};
    while (!pending.empty()) {
        const auto* item = pending.back(); pending.pop_back();
        if (std::holds_alternative<Record>(*item) || std::holds_alternative<UnresolvedReference>(*item))
            throw std::invalid_argument("plain values cannot contain relationships");
        if (const auto* number = std::get_if<double>(item); number && !std::isfinite(*number))
            throw std::invalid_argument("plain values require finite numbers");
        if (const auto* tuple = std::get_if<Tuple>(item)) for (const auto& child : *tuple) pending.push_back(&child);
    }
}
std::size_t selector_capacity(const UnresolvedReference& value) noexcept {
    auto result = value.selector.capacity() * sizeof(NamedValue);
    for (const auto& item : value.selector) result += item.name.capacity() + dynamic_capacity(item.value);
    return result;
}
std::size_t dynamic_capacity(const Value& value) noexcept {
    if (const auto* text = std::get_if<std::u16string>(&value)) return text->capacity() * sizeof(char16_t);
    if (const auto* selected = std::get_if<UnresolvedReference>(&value)) return selector_capacity(*selected);
    if (const auto* tuple = std::get_if<Tuple>(&value)) {
        auto result = tuple->capacity() * sizeof(Value);
        for (const auto& item : *tuple) result += dynamic_capacity(item);
        return result;
    }
    return 0;
}
}
} // namespace diptrace
