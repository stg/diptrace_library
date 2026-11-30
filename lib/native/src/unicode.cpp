#include <diptrace/unicode.hpp>
#include <diptrace/detail/utf8.hpp>
#include <cstdint>
#include <stdexcept>

namespace diptrace::unicode {
namespace {
[[noreturn]] void invalid() { throw std::invalid_argument("invalid Unicode encoding"); }
}
std::u16string from_utf8(std::string_view text) {
    std::u16string result; result.reserve(text.size());
    std::size_t at = 0;
    while (at < text.size()) {
        auto [point, width] = detail::utf8_scalar(text.size() - at, [&](std::size_t i) {
            return static_cast<unsigned char>(text[at + i]);
        });
        at += width;
        if (point < 0x10000) result.push_back(static_cast<char16_t>(point));
        else {
            point -= 0x10000; result.push_back(static_cast<char16_t>(0xd800 + (point >> 10)));
            result.push_back(static_cast<char16_t>(0xdc00 + (point & 1023u)));
        }
    }
    return result;
}
std::string to_utf8(std::u16string_view text) {
    std::string result; result.reserve(text.size());
    for (std::size_t at = 0; at < text.size(); ++at) {
        auto point = static_cast<std::uint32_t>(text[at]);
        if (point >= 0xd800 && point <= 0xdbff) {
            if (++at == text.size() || text[at] < 0xdc00 || text[at] > 0xdfff) invalid();
            point = 0x10000 + ((point - 0xd800) << 10) + (text[at] - 0xdc00);
        } else if (point >= 0xdc00 && point <= 0xdfff) invalid();
        if (point < 0x80) result.push_back(static_cast<char>(point));
        else if (point < 0x800) {
            result.push_back(static_cast<char>(0xc0u | (point >> 6))); result.push_back(static_cast<char>(0x80u | (point & 63u)));
        } else if (point < 0x10000) {
            result.push_back(static_cast<char>(0xe0u | (point >> 12))); result.push_back(static_cast<char>(0x80u | ((point >> 6) & 63u)));
            result.push_back(static_cast<char>(0x80u | (point & 63u)));
        } else {
            result.push_back(static_cast<char>(0xf0u | (point >> 18))); result.push_back(static_cast<char>(0x80u | ((point >> 12) & 63u)));
            result.push_back(static_cast<char>(0x80u | ((point >> 6) & 63u))); result.push_back(static_cast<char>(0x80u | (point & 63u)));
        }
    }
    return result;
}
} // namespace diptrace::unicode
