#pragma once

#include <diptrace/value.hpp>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>

namespace diptrace::detail {

struct PcbTeardropField {
    std::string_view name;
    std::u16string_view asc_name;
    Value default_value;
};

inline const std::array<PcbTeardropField, 10> pcb_teardrop_fields{{
    {"PadVia", u"Teardrop_PadVia", std::int64_t{0}},
    {"Smd", u"Teardrop_Smd", std::int64_t{0}},
    {"Trace", u"Teardrop_Trace", std::int64_t{0}},
    {"TJunc", u"Teardrop_TJunction", std::int64_t{0}},
    {"PadViaWidth", u"Teardrop_PadVia_Width", .7},
    {"PadViaLength", u"Teardrop_PadVia_Length", .3},
    {"SmdWidth", u"Teardrop_Smd_Width", 2.},
    {"SmdLength", u"Teardrop_Smd_Length", 1.},
    {"TraceLength", u"Teardrop_Trace_Length", 1.},
    {"TJuncLength", u"Teardrop_TJunction_Length", 1.},
}};

inline bool default_pcb_teardrop_fields(std::span<const NamedValue> values) {
    return std::ranges::equal(values, pcb_teardrop_fields, [](const NamedValue& saved, const PcbTeardropField& field) {
        return saved.name == field.name && saved.value == field.default_value;
    });
}

} // namespace diptrace::detail
