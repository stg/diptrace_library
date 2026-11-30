#pragma once

#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <array>

namespace diptrace::detail {

inline constexpr std::array pcb_marking_labels{"RefDes", "Name", "Value", "Pattern", "Manufacturer", "Datasheet"};
inline constexpr std::array pcb_marking_sides{"Silk", "Assy"};

inline constexpr std::int64_t legacy_global_marking_edge(std::int64_t alignment) {
    return alignment >= 0 && alignment <= 6 ? alignment + 1 : alignment;
}

inline std::string pcb_marking_prefix(std::string_view label, std::string_view separator, std::string_view side) {
    auto result = std::string(label);
    result.append(separator).append(side);
    return result;
}

inline std::u16string pcb_marking_field_key(std::u16string name) {
    std::erase(name, u' ');
    return lowercase_text(name);
}

} // namespace diptrace::detail
