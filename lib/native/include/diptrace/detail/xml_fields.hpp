#pragma once
#include <diptrace/detail/xml_input.hpp>

namespace diptrace::detail {
// Small active-record state for streaming readers. Attributes and scalar child
// values may arrive in either order. Raw numeric text exists only until this
// record closes; exact integer extraction must precede its disposal. This is
// neither a document tree nor authored model metadata.
class XMLFields {
public:
    XMLFields() = default;
    XMLFields(std::span<const xml::Attribute> attributes, const XMLVocabulary& vocabulary,
              std::string_view parent, xml::Position position);
    void insert(std::string name, std::string raw, XMLRole role, xml::Position position);
    // A known structural child occupies its singleton name without retaining
    // that child's records. Repeated rows belong to the child container.
    void claim(std::string_view name, xml::Position position);
    [[nodiscard]] bool has(std::string_view name) const;
    [[nodiscard]] std::optional<XMLValue> take(std::string_view name);
    [[nodiscard]] XMLValue required(std::string_view name);
    [[nodiscard]] double number(std::string_view name, double fallback);
    [[nodiscard]] std::int64_t integer(std::string_view name, std::int64_t fallback);
    [[nodiscard]] bool boolean(std::string_view name, bool fallback);
    [[nodiscard]] std::u16string text(std::string_view name, std::u16string_view fallback);
    void finish() const;
private:
    struct Entry { std::string name, raw; XMLRole role; xml::Position position; bool used = false; };
    std::vector<Entry> values_;
    xml::Position position_{};
};
} // namespace diptrace::detail
