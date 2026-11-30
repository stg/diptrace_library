#include <diptrace/detail/xml_input.hpp>
#include <diptrace/unicode.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace diptrace::detail {
namespace {
bool space(char16_t c) {
    return (c >= 9 && c <= 13) || (c >= 28 && c <= 32) || c == 0x85 || c == 0xa0
        || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029
        || c == 0x202f || c == 0x205f || c == 0x3000;
}
bool continuation(unsigned char c) { return (c & 0xc0) == 0x80; }
std::string_view trimmed(std::string_view text) {
    while (!text.empty()) {
        if (static_cast<unsigned char>(text.front()) < 128) {
            if (!space(static_cast<char16_t>(text.front()))) break;
            text.remove_prefix(1); continue;
        }
        std::size_t count = 1;
        while (count < text.size() && continuation(static_cast<unsigned char>(text[count]))) ++count;
        const auto decoded = unicode::from_utf8(text.substr(0, count));
        if (decoded.size() != 1 || !space(decoded.front())) break;
        text.remove_prefix(count);
    }
    while (!text.empty()) {
        if (static_cast<unsigned char>(text.back()) < 128) {
            if (!space(static_cast<char16_t>(text.back()))) break;
            text.remove_suffix(1); continue;
        }
        auto begin = text.size()-1;
        while (begin && continuation(static_cast<unsigned char>(text[begin]))) --begin;
        const auto decoded = unicode::from_utf8(text.substr(begin));
        if (decoded.size() != 1 || !space(decoded.front())) break;
        text = text.substr(0, begin);
    }
    return text;
}
std::int64_t subtract(std::int64_t a, std::int64_t b) {
    if (b > 0 && a < std::numeric_limits<std::int64_t>::min()+b) return std::numeric_limits<std::int64_t>::min();
    if (b < 0 && a > std::numeric_limits<std::int64_t>::max()+b) return std::numeric_limits<std::int64_t>::max();
    return a-b;
}
struct Decimal {
    std::string_view text, mantissa;
    xml::Position position;
    bool negative = false, nonzero = false;
    std::size_t digits = 0, fractional = 0, leading_zeroes = 0;
    std::int64_t exponent = 0;
    [[noreturn]] void error(std::string message) const { throw xml::Error(position, std::move(message)); }
    explicit Decimal(std::string_view raw, xml::Position at) : text(trimmed(raw)), position(at) {
        if (text.empty()) error("expected an XML number");
        std::size_t i = text.front() == '+' || text.front() == '-' ? 1 : 0;
        negative = text.front() == '-'; const auto first = i;
        auto digit = [&](bool fraction) {
            ++digits; fractional += fraction ? 1 : 0;
            if (text[i] != '0') nonzero = true;
            if (!nonzero) ++leading_zeroes;
            ++i;
        };
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') digit(false);
        if (i < text.size() && text[i] == '.') {
            ++i; while (i < text.size() && text[i] >= '0' && text[i] <= '9') digit(true);
        }
        if (!digits) error("expected an XML number");
        mantissa = text.substr(first, i-first);
        if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
            ++i; bool minus = false;
            if (i < text.size() && (text[i] == '+' || text[i] == '-')) minus = text[i++] == '-';
            const auto begin = i;
            // Exponents beyond the token length plus binary64's decimal range
            // cannot be cancelled by its mantissa. Saturate for classification
            // instead of overflowing or allocating an arbitrary-size integer.
            constexpr auto margin = std::numeric_limits<double>::max_exponent10
                + std::numeric_limits<double>::max_digits10 + 2;
            const auto maximum = std::numeric_limits<std::int64_t>::max();
            const auto cap = text.size() > static_cast<std::uint64_t>(maximum-margin) ? maximum
                : static_cast<std::int64_t>(text.size())+margin;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
                const auto value = static_cast<std::int64_t>(text[i++]-'0');
                exponent = exponent > (cap-value)/10 ? cap : exponent*10+value;
            }
            if (i == begin) error("expected digits in an XML exponent");
            if (minus) exponent = -exponent;
        }
        if (i != text.size()) error("expected an unqualified XML number");
    }
    std::int64_t integer() const {
        if (!nonzero) return 0;
        const auto shift = subtract(exponent, static_cast<std::int64_t>(fractional));
        std::size_t keep = digits;
        if (shift < 0) {
            if (shift < -static_cast<std::int64_t>(digits)) error("expected an integral XML value");
            keep -= static_cast<std::size_t>(-shift);
        }
        const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + (negative ? 1u : 0u);
        std::uint64_t value = 0;
        const auto append = [&](unsigned digit) {
            if (value > (limit-digit)/10) error("XML integer is out of range");
            value = value*10+digit;
        };
        std::size_t position_in_digits = 0;
        for (const auto c : mantissa) if (c != '.') {
            if (position_in_digits++ < keep) append(static_cast<unsigned>(c-'0'));
            else if (c != '0') error("expected an integral XML value");
        }
        if (shift > std::numeric_limits<std::int64_t>::digits10+1) error("XML integer is out of range");
        for (std::int64_t i = 0; i < shift; ++i) append(0);
        if (negative && value == limit) return std::numeric_limits<std::int64_t>::min();
        return negative ? -static_cast<std::int64_t>(value) : static_cast<std::int64_t>(value);
    }
    double number() const {
        if (!nonzero) return negative ? -0. : 0.;
        auto raw = text; if (raw.front() == '+') raw.remove_prefix(1);
        double result = 0;
        const auto decoded = std::from_chars(raw.data(), raw.data()+raw.size(), result, std::chars_format::general);
        if (decoded.ec == std::errc::result_out_of_range) {
            // The grammar and mantissa are valid. An out-of-range value below
            // one is underflow; binary64 naturally modernizes it to signed zero.
            const auto order = subtract(exponent, static_cast<std::int64_t>(fractional));
            const auto adjusted = subtract(order, -static_cast<std::int64_t>(digits-leading_zeroes-1));
            if (adjusted < 0) return negative ? -0. : 0.;
            error("XML number is outside the finite binary64 range");
        }
        if (decoded.ec != std::errc{} || decoded.ptr != raw.data()+raw.size() || !std::isfinite(result))
            error("invalid finite XML number");
        return result;
    }
};
bool listed(std::span<const std::string_view> names, std::string_view name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}
bool listed(std::span<const XMLScopedName> names, std::string_view parent, std::string_view name) {
    return std::find(names.begin(), names.end(), XMLScopedName{parent, name}) != names.end();
}
}
void XMLValue::require(XMLRole expected) const {
    if (role_ != expected) throw xml::Error(position_, "XML scalar has the wrong declared type");
}
std::u16string XMLValue::text() const { require(XMLRole::text); return unicode::from_utf8(raw_); }
double XMLValue::number() const { require(XMLRole::number); return Decimal(raw_, position_).number(); }
std::int64_t XMLValue::integer() const { require(XMLRole::number); return Decimal(raw_, position_).integer(); }
bool XMLValue::boolean() const {
    require(XMLRole::boolean);
    if (raw_ != "Y" && raw_ != "N") throw xml::Error(position_, "expected Boolean Y or N");
    return raw_ == "Y";
}
std::int64_t XMLValue::choice(std::span<const std::string_view> labels, std::optional<std::string_view> negative) const {
    if (role_ == XMLRole::boolean) throw xml::Error(position_, "a Boolean is not an XML enum");
    for (std::size_t i = 0; i < labels.size(); ++i) if (raw_ == labels[i])
        return negative && raw_ == *negative ? -1 : static_cast<std::int64_t>(i);
    const auto value = Decimal(raw_, position_).integer();
    if (negative) for (std::size_t i = 0; i < labels.size(); ++i)
        if (labels[i] == *negative && value == static_cast<std::int64_t>(i)) return -1;
    return value;
}
XMLRole xml_attribute_role(const XMLVocabulary& vocabulary, std::string_view parent, std::string_view name) {
    if (listed(vocabulary.boolean_attributes.names, name) || listed(vocabulary.boolean_attributes.scoped, parent, name)) return XMLRole::boolean;
    return listed(vocabulary.number_attributes.names, name) || listed(vocabulary.number_attributes.scoped, parent, name) ? XMLRole::number : XMLRole::text;
}
XMLRole xml_content_role(const XMLVocabulary& vocabulary, std::string_view parent, std::string_view name) {
    if (listed(vocabulary.boolean_text.names, name) || listed(vocabulary.boolean_text.scoped, parent, name)) return XMLRole::boolean;
    return listed(vocabulary.number_text.names, name) || listed(vocabulary.number_text.scoped, parent, name) ? XMLRole::number : XMLRole::text;
}
XMLAttributes::XMLAttributes(std::span<const xml::Attribute> values, const XMLVocabulary& vocabulary, xml::Position at, std::string_view parent)
    : values_(values), vocabulary_(vocabulary), position_(at), parent_(parent) {
    if (values.size() > 64) extra_used_.resize((values.size()-1)/64);
}
bool XMLAttributes::used(std::size_t index) const {
    return ((index < 64 ? inline_used_ : extra_used_[(index/64)-1]) & (std::uint64_t{1} << (index%64))) != 0;
}
void XMLAttributes::consume(std::size_t index) {
    (index < 64 ? inline_used_ : extra_used_[(index/64)-1]) |= std::uint64_t{1} << (index%64);
}
std::optional<XMLValue> XMLAttributes::take(std::string_view name) {
    for (std::size_t i = 0; i < values_.size(); ++i) if (values_[i].name == name) {
        if (used(i)) throw xml::Error(position_, "XML attribute consumed twice: " + std::string(name));
        consume(i); return XMLValue(values_[i].value, xml_attribute_role(vocabulary_, parent_, name), position_);
    }
    return {};
}
XMLValue XMLAttributes::required(std::string_view name) {
    const auto found = take(name);
    if (!found) throw xml::Error(position_, "missing XML attribute: " + std::string(name));
    return *found;
}
double XMLAttributes::number(std::string_view name, double fallback) { const auto value = take(name); return value ? value->number() : fallback; }
std::int64_t XMLAttributes::integer(std::string_view name, std::int64_t fallback) { const auto value = take(name); return value ? value->integer() : fallback; }
bool XMLAttributes::boolean(std::string_view name, bool fallback) { const auto value = take(name); return value ? value->boolean() : fallback; }
std::u16string XMLAttributes::text(std::string_view name, std::u16string_view fallback) { const auto value = take(name); return value ? value->text() : std::u16string(fallback); }
void XMLAttributes::finish() const {
    for (std::size_t i = 0; i < values_.size(); ++i)
        if (!used(i)) throw xml::Error(position_, "unsupported XML attribute: " + std::string(values_[i].name));
}
} // namespace diptrace::detail
