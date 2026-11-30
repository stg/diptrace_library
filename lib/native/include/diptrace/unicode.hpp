#pragma once
#include <string>
#include <string_view>

namespace diptrace::unicode {
// Strict operation-boundary conversion. The model owns UTF16 code units;
// UTF8 interchange requires valid scalar values, without replacement characters.
[[nodiscard]] std::u16string from_utf8(std::string_view text);
[[nodiscard]] std::string to_utf8(std::u16string_view text);
}
