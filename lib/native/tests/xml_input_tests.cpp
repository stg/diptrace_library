#include <diptrace/detail/xml_input.hpp>
#include <diptrace/unicode.hpp>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

namespace {
#include "../src/generated/library_xml_dialects.inc"
using namespace diptrace;
using namespace diptrace::detail;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("XML input check failed: "+std::to_string(checks)); }
template<class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const xml::Error&) { caught = true; } check(caught);
}
XMLValue numeric(std::string_view value) { return {value, XMLRole::number, {27, 3, 7}}; }
void verify() {
    for (const auto text : {"0", "-0", "+0", ".0", "0.", "0e9999999999999999999999999"})
        check(numeric(text).number() == 0 && numeric(text).integer() == 0);
    check(numeric(".125").number() == .125 && numeric("+1.25e+2").number() == 125);
    check(numeric("  -1.25E-2 \r\n").number() == -.0125);
    check(numeric("1e-99999").number() == 0 && std::signbit(numeric("-1e-99999").number()));
    check(numeric("5e-324").number() == std::numeric_limits<double>::denorm_min());
    check(numeric("1.7976931348623157e308").number() == std::numeric_limits<double>::max());
    rejects([] { (void)numeric("1e309").number(); });
    for (const auto text : {"", "-", "+", ".", "+.", "1e", "1e+", "1e-", "1.2.3", "1%", "1 mm", "nan", "-nan", "inf", "0x10", "1 2", "1_000"})
        rejects([&] { (void)numeric(text).number(); });
    const auto padded = unicode::to_utf8(u"\u2003\u00a0+12.50\u202f\u3000");
    check(numeric(padded).number() == 12.5);
    check(numeric("9007199254740993.0").integer() == 9'007'199'254'740'993LL);
    check(numeric("9.223372036854775807e18").integer() == std::numeric_limits<std::int64_t>::max());
    check(numeric("-9.223372036854775808e18").integer() == std::numeric_limits<std::int64_t>::min());
    check(numeric("2300e-2").integer() == 23 && numeric("-0.023e3").integer() == -23);
    for (const auto text : {"9223372036854775808", "-9223372036854775809", "18446744073709551615", "1e99999", "1e-99999", "9223372036854775806.9", ".1", "1.01"})
        rejects([&] { (void)numeric(text).integer(); });
    std::mt19937_64 random(42);
    for (unsigned i = 0; i < 10'000; ++i) {
        const auto value = std::bit_cast<std::int64_t>(random());
        const auto text = std::to_string(value);
        check(numeric(text).integer() == value);
        check(numeric(text+".000e+0").integer() == value);
    }
    constexpr std::string_view choices[]{"Top", "Bottom", "None"};
    check(XMLValue("Bottom", XMLRole::text, {}).choice(choices, "None") == 1);
    check(XMLValue("None", XMLRole::text, {}).choice(choices, "None") == -1);
    check(XMLValue("2.0e0", XMLRole::text, {}).choice(choices, "None") == -1);
    check(numeric("-5").choice(choices, "None") == -5);
    rejects([&] { (void)XMLValue("top", XMLRole::text, {}).choice(choices); });
    rejects([&] { (void)XMLValue("Y", XMLRole::boolean, {}).choice(choices); });
    check(XMLValue("Y", XMLRole::boolean, {}).boolean() && !XMLValue("N", XMLRole::boolean, {}).boolean());
    rejects([] { (void)XMLValue(" Y ", XMLRole::boolean, {}).boolean(); });
    rejects([] { (void)numeric("1").boolean(); });
    rejects([] { (void)XMLValue("1", XMLRole::text, {}).integer(); });
    rejects([] { (void)numeric("1").text(); });
    check(XMLValue("001", XMLRole::text, {}).text() == u"001");

    constexpr std::string_view numbers[]{"Id", "X"}, flags[]{"Enabled"};
    constexpr XMLScopedName scoped_number[]{{"Category", "Index"}}, scoped_boolean[]{{"Option", "Flag"}};
    const XMLVocabulary vocabulary{{numbers, scoped_number}, {flags, scoped_boolean}, {{}, scoped_number}, {}};
    check(xml_attribute_role(vocabulary, "Pad", "Id") == XMLRole::number);
    check(xml_attribute_role(vocabulary, "Category", "Index") == XMLRole::number);
    check(xml_attribute_role(vocabulary, "Pad", "Index") == XMLRole::text);
    check(xml_attribute_role(vocabulary, "Option", "Flag") == XMLRole::boolean);
    check(xml_content_role(vocabulary, "Category", "Index") == XMLRole::number);
    check(xml_content_role(vocabulary, "Pad", "Id") == XMLRole::text);
    const xml::Attribute attributes[]{{"Id", "9007199254740993.0"}, {"Enabled", "N"}, {"Label", "001"}, {"X", "1.25"}};
    XMLAttributes input(attributes, vocabulary, {});
    check(input.integer("Id", 0) == 9'007'199'254'740'993LL);
    check(!input.boolean("Enabled", true) && input.text("Label", u"") == u"001" && input.number("X", 0) == 1.25);
    check(input.number("Missing", 4) == 4 && input.text("Absent", u"fallback") == u"fallback");
    input.finish();
    rejects([&] { (void)input.take("Id"); });
    rejects([&] { (void)input.required("Missing"); });
    XMLAttributes unused(attributes, vocabulary, {});
    rejects([&] { unused.finish(); });
    try { (void)numeric("1.1").integer(); }
    catch (const xml::Error& error) { check(error.position().byte == 27 && error.position().line == 3 && error.position().column == 7); }

    std::vector<std::string> names; names.reserve(130);
    std::vector<xml::Attribute> many;
    for (unsigned i = 0; i < 130; ++i) names.push_back("Field"+std::to_string(i));
    for (const auto& name : names) many.push_back({name, "text"});
    XMLAttributes expanded(many, vocabulary, {});
    for (const auto& name : names) check(expanded.required(name).text() == u"text");
    expanded.finish();
    const XMLVocabulary physical{{pattern_number_attributes, pattern_number_attributes_scoped},
        {pattern_boolean_attributes, pattern_boolean_attributes_scoped}, {pattern_number_text, pattern_number_text_scoped},
        {pattern_boolean_text, pattern_boolean_text_scoped}};
    const XMLVocabulary logical{{component_number_attributes, component_number_attributes_scoped},
        {component_boolean_attributes, component_boolean_attributes_scoped}, {component_number_text, component_number_text_scoped},
        {component_boolean_text, component_boolean_text_scoped}};
    check(xml_attribute_role(physical, "Pad", "Number") == XMLRole::number);
    check(xml_content_role(physical, "Pad", "Number") == XMLRole::text);
    check(xml_content_role(physical, "Category", "Index") == XMLRole::number);
    check(xml_attribute_role(logical, "Pin", "SignalDelay") == XMLRole::number);
    check(xml_attribute_role(physical, "Pin", "SignalDelay") == XMLRole::text);
    check(xml_attribute_role(logical, "Pin", "ShowName") == XMLRole::boolean);
}
}
int main() {
    try { verify(); std::cout << checks << " XML input scalar checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
