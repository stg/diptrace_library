#include <diptrace/detail/xml_fields.hpp>
#include <algorithm>

namespace diptrace::detail {
XMLFields::XMLFields(std::span<const xml::Attribute> attributes, const XMLVocabulary& vocabulary,
                     std::string_view parent, xml::Position position) : position_(position) {
    values_.reserve(attributes.size());
    for (const auto& value : attributes)
        insert(std::string(value.name), std::string(value.value), xml_attribute_role(vocabulary, parent, value.name), position);
}
void XMLFields::insert(std::string name, std::string raw, XMLRole role, xml::Position position) {
    if (has(name)) throw xml::Error(position, "duplicate XML field: "+name);
    values_.push_back({std::move(name), std::move(raw), role, position});
}
void XMLFields::claim(std::string_view name, xml::Position position) {
    insert(std::string(name), {}, XMLRole::text, position); values_.back().used = true;
}
bool XMLFields::has(std::string_view name) const {
    return std::any_of(values_.begin(), values_.end(), [&](const auto& value) { return value.name == name; });
}
std::optional<XMLValue> XMLFields::take(std::string_view name) {
    for (auto& value : values_) if (value.name == name) {
        if (value.used) throw xml::Error(value.position, "XML field consumed twice: "+value.name);
        value.used = true; return XMLValue(value.raw, value.role, value.position);
    }
    return {};
}
XMLValue XMLFields::required(std::string_view name) {
    const auto value = take(name);
    if (!value) throw xml::Error(position_, "missing XML field: "+std::string(name));
    return *value;
}
double XMLFields::number(std::string_view name, double fallback) { const auto v = take(name); return v ? v->number() : fallback; }
std::int64_t XMLFields::integer(std::string_view name, std::int64_t fallback) { const auto v = take(name); return v ? v->integer() : fallback; }
bool XMLFields::boolean(std::string_view name, bool fallback) { const auto v = take(name); return v ? v->boolean() : fallback; }
std::u16string XMLFields::text(std::string_view name, std::u16string_view fallback) { const auto v = take(name); return v ? v->text() : std::u16string(fallback); }
void XMLFields::finish() const {
    for (const auto& value : values_) if (!value.used) throw xml::Error(value.position, "unsupported XML field: "+value.name);
}
} // namespace diptrace::detail
