#pragma once
#include <diptrace/xml.hpp>
#include <optional>
#include <utility>

namespace diptrace::detail {
enum class XMLRole { text, number, boolean };
using XMLScopedName = std::pair<std::string_view, std::string_view>;
struct XMLNames { std::span<const std::string_view> names{}; std::span<const XMLScopedName> scoped{}; };
struct XMLVocabulary { XMLNames number_attributes{}, boolean_attributes{}, number_text{}, boolean_text{}; };

// Borrowed lexical scalar, never resident model data. XML attribute/content
// roles select its type. Integer extraction reads the decimal token directly:
// identifiers beyond binary64's exact range must not pass through a double.
class XMLValue {
public:
    XMLValue(std::string_view raw, XMLRole role, xml::Position position)
        : raw_(raw), role_(role), position_(position) {}
    [[nodiscard]] std::string_view raw() const noexcept { return raw_; }
    [[nodiscard]] XMLRole role() const noexcept { return role_; }
    [[nodiscard]] std::u16string text() const;
    [[nodiscard]] double number() const;
    [[nodiscard]] std::int64_t integer() const;
    [[nodiscard]] bool boolean() const;
    [[nodiscard]] std::int64_t choice(std::span<const std::string_view> labels,
                                    std::optional<std::string_view> negative = {}) const;
private:
    std::string_view raw_;
    XMLRole role_;
    xml::Position position_;
    void require(XMLRole expected) const;
};
[[nodiscard]] XMLRole xml_attribute_role(const XMLVocabulary&, std::string_view parent, std::string_view name);
[[nodiscard]] XMLRole xml_content_role(const XMLVocabulary&, std::string_view parent, std::string_view name);

// Lives only within a start callback, just like Expat's borrowed attributes.
// A small inline consumption mask avoids a heap allocation on normal rows;
// larger input records have the identical grammar with an expanded mask.
class XMLAttributes {
public:
    XMLAttributes(std::span<const xml::Attribute>, const XMLVocabulary&, xml::Position, std::string_view parent = {});
    [[nodiscard]] std::optional<XMLValue> take(std::string_view name);
    [[nodiscard]] XMLValue required(std::string_view name);
    [[nodiscard]] double number(std::string_view name, double fallback);
    [[nodiscard]] std::int64_t integer(std::string_view name, std::int64_t fallback);
    [[nodiscard]] bool boolean(std::string_view name, bool fallback);
    [[nodiscard]] std::u16string text(std::string_view name, std::u16string_view fallback);
    void finish() const;
private:
    std::span<const xml::Attribute> values_;
    const XMLVocabulary& vocabulary_;
    xml::Position position_;
    std::string_view parent_;
    std::uint64_t inline_used_ = 0;
    std::vector<std::uint64_t> extra_used_;
    [[nodiscard]] bool used(std::size_t index) const;
    void consume(std::size_t index);
};
} // namespace diptrace::detail
