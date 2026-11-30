#include <diptrace/wire.hpp>

#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace {
unsigned checks = 0;

void check(bool valid) {
    ++checks;
    if (!valid) {
        throw std::runtime_error("wire check failed: " + std::to_string(checks));
    }
}

template<class Exception, class Action> void rejects(Action action) {
    bool rejected = false;
    try {
        action();
    } catch (const Exception&) {
        rejected = true;
    }
    check(rejected);
}

void fields_and_boundaries() {
    using namespace diptrace::wire;
    Writer writer;
    writer.integer(-1'000'000);
    writer.integer(1'000'000);
    writer.number(-100'000.);
    writer.number(0.00015);
    writer.boolean(false);
    writer.boolean(true);
    writer.color(0x123456);
    const std::u16string text{u'A', static_cast<char16_t>(0x03a9),
        static_cast<char16_t>(0xd83d), static_cast<char16_t>(0xde00),
        static_cast<char16_t>(0xd800), u'\0'};
    writer.text(text);
    Reader reader(writer.data());
    check(reader.integer() == -1'000'000);
    check(reader.integer() == 1'000'000);
    check(reader.number() == -100'000.);
    check(reader.number() == 0.0002);
    check(!reader.boolean() && reader.boolean());
    check(reader.color() == 0x123456);
    check(reader.text() == text);
    check(reader.remaining() == 0);
    rejects<ReadError>([&] { reader.take(1); });
    for (std::size_t size = 0; size < writer.data().size(); ++size) {
        Reader truncated(std::span(writer.data()).first(size));
        rejects<ReadError>([&] {
            truncated.integer(); truncated.integer(); truncated.number(); truncated.number();
            truncated.boolean(); truncated.boolean(); truncated.color(); truncated.text();
        });
    }
    const std::array<std::uint8_t, 3> color{0x56, 0x34, 0x12};
    check(Reader(color).color() == 0x123456);
    const std::array<std::uint8_t, 1> invalid_boolean{2};
    rejects<ReadError>([&] { Reader(invalid_boolean).boolean(); });
    Writer count;
    count.integer(2);
    count.boolean(false);
    count.boolean(false);
    check(Reader(count.data()).count("items") == 2);
    Reader short_count(std::span(count.data()).first(3));
    rejects<ReadError>([&] { short_count.count("items"); });
}

void independent_wire_examples() {
    using namespace diptrace::wire;
    const std::array<std::uint8_t, 3> zero_integer{0x0f, 0x42, 0x40};
    const std::array<std::uint8_t, 4> zero_number{0x3b, 0x9a, 0xca, 0x00};
    const std::array<std::uint8_t, 6> text{0, 2, 0, 0x41, 3, 0xa9};
    check(Reader(zero_integer).integer() == 0);
    check(Reader(zero_number).number() == 0.);
    check(Reader(text).text() == u"A\u03a9");
    Writer writer;
    writer.integer(0);
    writer.number(0.);
    writer.text(u"A\u03a9");
    const std::vector<std::uint8_t> expected{
        0x0f, 0x42, 0x40, 0x3b, 0x9a, 0xca, 0, 0, 2, 0, 0x41, 3, 0xa9};
    check(writer.data() == expected);
    const std::array<std::uint8_t, 3> maximum_integer{0xff, 0xff, 0xff};
    check(Reader(maximum_integer).integer() == 15'777'215);
}

void decimal_quantization() {
    using namespace diptrace::wire;
    check(number_ticks(0.00005) == 0);
    check(number_ticks(0.00015) == 2);
    check(number_ticks(0.00025) == 2);
    check(number_ticks(1.00005) == 10000);
    check(number_ticks(-0.00015) == -2);
    check(number_ticks(100'000.) == 1'000'000'000);
    check(number_ticks(-100'000.) == -1'000'000'000);
    check(number_ticks(std::numeric_limits<double>::denorm_min()) == 0);
    check(number_ticks(0.) == 0 && number_ticks(-0.) == 0);
    for (const auto value : {0.1, -0.1234, 0.0002, 1.2345, 10000.125}) {
        Writer writer;
        writer.number(value);
        check(Reader(writer.data()).number() == value);
    }
    Writer writer;
    rejects<std::invalid_argument>([&] { writer.number(std::numeric_limits<double>::quiet_NaN()); });
    rejects<std::invalid_argument>([&] { writer.number(std::numeric_limits<double>::infinity()); });
    rejects<std::invalid_argument>([&] { writer.number(100000.00001); });
    rejects<std::invalid_argument>([&] { writer.integer(1'000'001); });
    rejects<std::invalid_argument>([&] { writer.color(0x1000000); });
    rejects<std::invalid_argument>([&] { writer.text(std::u16string(65536, u'x')); });
    check(writer.data().empty());
}

void streamed_output() {
    using namespace diptrace::wire;
    constexpr std::streamsize chunk = 64 * 1024;
    struct ChunkSink : std::stringbuf {
        unsigned writes = 0;
        std::streamsize xsputn(const char* value, std::streamsize size) override {
            ++writes;
            if (size > chunk) return 0;
            return std::stringbuf::xsputn(value, size);
        }
    } sink;
    std::ostream stream(&sink);
    Writer streamed(&stream), buffered;
    const auto emit = [](Writer& writer) {
        writer.number(-0.12345);
        writer.text(std::u16string(65'535, u'\u4e2d'));
        writer.bytes(std::vector<std::uint8_t>(150'000, 0xe9));
        writer.integer(143);
        writer.boolean(false);
        writer.color(0x123456);
    };
    emit(streamed);
    emit(buffered);
    rejects<std::logic_error>([&] { (void)streamed.data(); });
    check(std::move(streamed).finish().empty());
    const auto& expected = buffered.data();
    check(sink.writes >= 4
        && sink.str() == std::string_view(reinterpret_cast<const char*>(expected.data()), expected.size()));

    std::ostream failed(nullptr);
    Writer unwritable(&failed);
    unwritable.boolean(true);
    rejects<std::runtime_error>([&] { (void)std::move(unwritable).finish(); });
}
} // namespace

int main(int argc, char** argv) {
    try {
        // Private/future CI property checks send exact IEEE-754 input bits;
        // decimal parsing in a test harness cannot perturb halfway inputs.
        if (argc == 2 && std::string_view(argv[1]) == "--ticks") {
            std::string line;
            while (std::getline(std::cin, line)) {
                std::uint64_t bits = 0;
                const auto parsed = std::from_chars(line.data(), line.data() + line.size(), bits, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != line.data() + line.size()) {
                    throw std::invalid_argument("test input requires hexadecimal double bits");
                }
                try {
                    std::cout << diptrace::wire::number_ticks(std::bit_cast<double>(bits)) << '\n';
                } catch (const std::invalid_argument&) {
                    std::cout << "!\n";
                }
            }
            return 0;
        }
        fields_and_boundaries();
        independent_wire_examples();
        decimal_quantization();
        streamed_output();
        std::cout << "wire checks passed: " << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
