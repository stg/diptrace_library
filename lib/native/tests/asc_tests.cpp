#include <diptrace/asc.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/unicode.hpp>
#include <diptrace/wire.hpp>

#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>

namespace {
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("ASC check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Exception&) { rejected = true; }
    check(rejected);
}
using namespace diptrace::asc;

void stream_and_layout() {
    const std::u16string input = u"\u2003(Root 12 (Child \"a\\b\n(c)\" Y N \"Y\" \"N\") 25% Top.Cu)\r\n(Next)";
    Reader reader(input);
    const auto first = reader.peek();
    check(first.kind == Kind::open && first.start == 1 && reader.position() == 0);
    reader.begin(u"Root");
    check(reader.depth() == 1 && reader.integer() == 12);
    reader.begin(u"Child");
    const auto text = reader.text();
    check(text == u"a\\b\n(c)");
    check(reader.boolean() && !reader.boolean() && reader.boolean() && !reader.boolean());
    reader.end();
    const auto percent = reader.number();
    check(percent.value == 25. && percent.percent);
    check(reader.symbol() == u"Top.Cu");
    reader.end();
    reader.begin(u"Next"); reader.end();
    check(!reader.begin()); reader.finish();

    Writer writer;
    writer.begin(u"Root"); writer.integer(12);
    writer.begin(u"Child"); writer.text(text); writer.boolean(true); writer.boolean(false);
    writer.end(); writer.number(25, true); writer.symbol(u"Top.Cu"); writer.end();
    writer.begin(u"Next"); writer.end();
    writer.begin(u"Items"); writer.integer(0); writer.end_section();
    writer.begin_text_block("ModelBody", "cl_"); writer.text(u".model A"); writer.text(u"+ params"); writer.end();
    check(writer.finish() == u"(Root 12\n  (Child \"a\\b\n(c)\" \"Y\" \"N\")\n  25%\n  Top.Cu\n)\n"
        u"(Next\n)\n(Items 0\n)\n(cl_ModelBody\n  \".model A\"\n  \"+ params\"\n)\n");
    const std::u16string unusual{u'\0', char16_t(0xd800), char16_t(0xd83d), char16_t(0xde00)};
    Writer strings; strings.begin(u"Text"); strings.text(unusual); strings.end();
    Reader unicode(strings.finish()); unicode.begin(u"Text");
    check(unicode.text() == unusual); unicode.end(); unicode.finish();
}

void scalar_domains() {
    Reader integers(u"(N -9223372036854775808 9223372036854775807 -0 0001 5.000 -00012.0)");
    integers.begin(u"N");
    check(integers.integer() == std::numeric_limits<std::int64_t>::min());
    check(integers.integer() == std::numeric_limits<std::int64_t>::max());
    check(integers.integer() == 0 && integers.integer() == 1);
    check(integers.integer() == 5 && integers.integer() == -12);
    integers.end(); integers.finish();
    for (const auto value : {u"9223372036854775808", u"-9223372036854775809", u"0.000000000000000000000000001", u"1%", u"\"1\"", u".1", u"1.", u"+1", u"1e2"}) {
        const auto input = std::u16string(u"(N ") + value + u")";
        Reader reader(input); reader.begin(u"N");
        const auto before = reader.position();
        rejects<Error>([&] { reader.integer(); });
        check(reader.position() == before);
    }
    Reader count(u"(Items 2 (A)(B))"); count.begin(u"Items");
    check(count.count() == 2);
    count.begin(u"A"); count.end(); count.begin(u"B"); count.end(); count.end(); count.finish();
    for (const auto value : {u"-1", u"2.0", u"2%", u"1000000", u"4294967296"}) {
        const auto input = std::u16string(u"(N ") + value + u")";
        Reader reader(input); reader.begin(u"N"); rejects<Error>([&] { reader.count(); });
    }
    for (const auto value : {u"1", u"0", u"yes", u"n", u"\"true\""}) {
        const auto input = std::u16string(u"(N ") + value + u")";
        Reader reader(input); reader.begin(u"N"); rejects<Error>([&] { reader.boolean(); });
    }
    for (const auto value : {u"nan", u"inf", u"1e2", u"+1", u"1.", u".1", u"\"2\""}) {
        const auto input = std::u16string(u"(N ") + value + u")";
        Reader reader(input); reader.begin(u"N"); rejects<Error>([&] { reader.number(); });
    }
    Reader symbols(u"(N 1e2 +1 .1 1. \u03a9)"); symbols.begin(u"N");
    for (const auto expected : {u"1e2", u"+1", u".1", u"1.", u"\u03a9"}) check(symbols.symbol() == expected);
    symbols.end(); symbols.finish();
    const auto huge = std::u16string(u"(N ") + std::u16string(400, u'9') + u")";
    Reader overflow(huge); overflow.begin(u"N"); rejects<Error>([&] { overflow.number(); });
    const auto long_zero = std::u16string(u"(N 0.") + std::u16string(500, u'0') + u")";
    Reader zero(long_zero); zero.begin(u"N"); check(zero.number().value == 0); zero.end(); zero.finish();
}

void malformed_and_libraries() {
    for (const auto value : {u"()", u"(1)", u"(\"Name\")", u"(Name.Dot)", u"word", u")"})
        rejects<Error>([&] { Reader(value).begin(); });
    Reader open(u"(Open"); open.begin(u"Open");
    rejects<Error>([&] { open.finish(); }); rejects<Error>([&] { open.end(); });
    Reader text(u"(Open \"unfinished"); text.begin(u"Open");
    try { text.text(); check(false); } catch (const Error& error) { check(error.offset() == 6); }
    Reader trailing(u"(A))"); trailing.begin(u"A"); trailing.end();
    rejects<Error>([&] { trailing.finish(); }); rejects<Error>([&] { trailing.end(); });
    Reader nested(u"(A ())", Dialect::library); nested.begin(u"A");
    rejects<Error>([&] { nested.begin(); });
    Reader invalid_tail(u"()(A)", Dialect::library); rejects<Error>([&] { invalid_tail.begin(); });
    Reader library(u"(A) () \n", Dialect::library); library.begin(u"A"); library.end();
    check(!library.begin()); library.finish();
    Reader unterminated(u"(A)", Dialect::library); unterminated.begin(u"A"); unterminated.end();
    check(!unterminated.begin()); unterminated.finish();

    Writer writer;
    rejects<std::logic_error>([&] { writer.end(); });
    rejects<std::logic_error>([&] { writer.text(u"orphan"); });
    rejects<std::invalid_argument>([&] { writer.begin(u"bad-name"); });
    writer.begin(u"A");
    rejects<std::logic_error>([&] { (void)writer.finish(); });
    rejects<std::logic_error>([&] { writer.library_end(); });
    rejects<std::invalid_argument>([&] { writer.text(u"a\"b"); });
    for (const auto value : {u"", u"123", u"12%", u"a b", u"a(b", u"a\"b"})
        rejects<std::invalid_argument>([&] { writer.symbol(value); });
    rejects<std::invalid_argument>([&] { writer.number(std::numeric_limits<double>::infinity()); });
    rejects<std::invalid_argument>([&] { writer.number(std::numeric_limits<double>::quiet_NaN()); });
    writer.end(); writer.library_end();
    check(writer.finish() == u"(A\n)\n()\n");
    rejects<std::logic_error>([&] { writer.library_end(); });
    rejects<std::logic_error>([&] { writer.begin(u"TooLate"); });

    // No recursion or intermediate syntax nodes are needed for deep input.
    std::u16string deep;
    constexpr unsigned depth = 20'000;
    for (unsigned i = 0; i < depth; ++i) deep += u"(A";
    deep.append(depth, u')');
    Reader cursor(deep);
    for (unsigned i = 0; i < depth; ++i) cursor.begin(u"A");
    check(cursor.depth() == depth);
    for (unsigned i = 0; i < depth; ++i) cursor.end();
    cursor.finish();
}

void numeric_stability() {
    const auto roundtrip = [](double value) {
        Writer writer; writer.begin(u"N"); writer.number(value); writer.end();
        check(writer.finish().find_first_of(u"eE") == std::u16string::npos);
        Reader reader(writer.finish()); reader.begin(u"N");
        const auto result = reader.number(); reader.end(); reader.finish();
        check(!result.percent && std::bit_cast<std::uint64_t>(value) == std::bit_cast<std::uint64_t>(result.value));
        Writer again; again.begin(u"N"); again.number(result.value); again.end();
        check(again.finish() == writer.finish());
    };
    for (const auto value : {0., -0., 1., -1., .00005, 1e-100, 1e100,
            std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::min(),
            std::numeric_limits<double>::max(), std::nextafter(1., 2.), std::nextafter(1., 0.)}) roundtrip(value);
    std::mt19937_64 random(0xc0de2020);
    for (unsigned i = 0; i < 10'000; ++i) {
        const auto value = std::bit_cast<double>(random());
        if (std::isfinite(value)) roundtrip(value);
    }

    const auto same_rounded_text = [](double value) {
        Writer expected, direct;
        expected.begin("Number"); direct.begin("Number");
        expected.number(diptrace::detail::round_four_decimals(value), true);
        direct.number_four_decimals(value, true);
        expected.end(); direct.end();
        check(direct.finish() == expected.finish());
    };
    constexpr auto limit = diptrace::detail::unique_four_decimal_limit;
    for (const auto value : {0., -0., 0.00005, 0.00015, -12.34565, -0.0001, 99.99995, 100'000.,
            std::nextafter(limit, 0.), limit, -limit, 0x1p48, std::numeric_limits<double>::max()})
        same_rounded_text(value);
    for (unsigned i = 0; i < 10'000; ++i) {
        const auto ticks = static_cast<std::int64_t>(random() % 20'000'000'001ULL) - 10'000'000'000LL;
        same_rounded_text(static_cast<double>(ticks) / 10'000.);
        same_rounded_text((static_cast<double>(ticks) + .5) / 10'000.);
    }
}

void encoded_sources() {
    const std::string cp1252 = "\xa0(Source \"caf\xe9\" \x85 \"\x80\" -2.0 25% \"Y\")";
    auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(cp1252.data()), cp1252.size());
    Reader encoded(bytes);
    check(encoded.peek().start == 1 && encoded.position() == 0);
    encoded.begin(u"Source");
    check(encoded.text() == u"caf\u00e9" && encoded.symbol() == u"\u2026");
    check(encoded.literal() == u"\"\u20ac\"");
    check(encoded.integer() == -2 && encoded.number().percent && encoded.boolean());
    encoded.end(); encoded.finish();

    // Put the first byte of a UTF-8 scalar at the end of one page, then
    // advance far enough for a copied cursor to revisit an evicted page.
    std::string content = "\xef\xbb\xbf(Root (cl_Inner \"";
    content.resize(65535, 'x');
    content += "\xf0\x9f\x98\x80\"";
    content.append(6 * 65536, ' ');
    content += "12 1844674407370955161600) (Last)) ()\xc2\xa0";
    std::istringstream stream(content);
    Reader root(stream, content.size(), {}, Dialect::library);
    check(root.position() == 3);
    const auto stable_name = root.begin();
    auto inner = root.ignoring_name_prefix(u"cl_");
    inner.begin(u"Inner");
    auto saved_text = inner;
    const auto decoded = inner.text();
    check(decoded.ends_with(u"\U0001f600") && decoded.front() == u'x');
    check(inner.strict_integer() == 12);
    rejects<Error>([&] { (void)inner.strict_integer(); });
    inner.discard_record_body();
    inner.begin(u"Last"); inner.end(); inner.end();
    check(!inner.begin() && stable_name == u"Root"); inner.finish();
    check(saved_text.text() == decoded && saved_text.integer() == 12);
    root.discard_record_body(); check(!root.begin()); root.finish();

    std::istringstream invalid("(Root \"\xf0\x80\x80\x80\")");
    Reader malformed(invalid, 13, Encoding::unicode);
    malformed.begin(u"Root");
    check(malformed.next_kind() == Kind::text);
    try { malformed.discard_record_body(); check(false); }
    catch (const Error& error) { check(error.offset() == 7); }
}

void stream_output() {
    const auto write = [](Writer& output, std::u16string_view value) {
        output.begin(u"Large"); output.text(value); output.number(-1.5); output.end(); output.library_end();
    };
    std::u16string large(16'375, u'x');
    large += u"\U0001f600";
    large.append(50'000, u'\u0416');
    Writer original;
    write(original, large);
    std::ostringstream utf8;
    Writer unicode_output(utf8, Encoding::unicode);
    write(unicode_output, large);
    unicode_output.finish_stream();
    check(utf8.str() == "\xef\xbb\xbf" + diptrace::unicode::to_utf8(original.finish()));

    std::u16string latin(50'000, u'\u20ac');
    Writer plain;
    write(plain, latin);
    std::ostringstream ansi;
    Writer ansi_output(ansi, Encoding::windows_1252);
    write(ansi_output, latin);
    ansi_output.finish_stream();
    const auto expected = diptrace::wire::encode_windows_1252(plain.finish(), false);
    check(ansi.str() == std::string(expected.begin(), expected.end()));

    std::ostream rejected(nullptr);
    Writer broken(rejected, Encoding::windows_1252);
    write(broken, u"component");
    rejects<std::runtime_error>([&] { broken.finish_stream(); });
}
}

int main() {
    try {
        stream_and_layout(); scalar_domains(); malformed_and_libraries(); numeric_stability(); encoded_sources(); stream_output();
        std::cout << checks << " ASC checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
