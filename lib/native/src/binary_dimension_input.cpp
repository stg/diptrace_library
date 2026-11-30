#include "binary_dimension_input.hpp"

namespace diptrace::detail {

BinaryDimension read_binary_dimension(wire::Reader& input, LibraryImport& rows,
        std::optional<LibraryImport::Node> parent, std::string_view type, bool unicode,
        std::initializer_list<NamedValue> placement) {
    const auto integer = [&] { return std::int64_t{input.integer()}; };
    const auto text = [&] { return unicode ? input.text() : wire::decode_windows_1252(input.ansi_bytes(3)); };
    const auto kind = integer();
    const auto endpoint = [&] { return LibraryEndpoint{integer(), integer(), integer(), integer()}; };
    const std::array ends{endpoint(), endpoint()};
    const auto layer = integer();
    const auto x1 = input.number(), y1 = input.number(), x2 = input.number(), y2 = input.number();
    const auto xd = input.number(), yd = input.number(), arrow = input.number();
    const auto units = integer();
    const auto vector = input.boolean();
    auto font = text();
    const auto size = integer();
    const auto scale = input.number(), width = input.number();
    const auto show = input.boolean();
    const auto angle = input.number();
    const auto external = integer(), pointer = integer();
    auto label = text();
    if (!parent) return {};
    std::vector<NamedValue> fields;
    fields.reserve(placement.size() + 20);
    fields.insert(fields.end(), placement.begin(), placement.end());
    std::array<NamedValue, 20> body{{
        {"Type", kind}, {"Layer", layer}, {"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2},
        {"XD", xd}, {"YD", yd}, {"ArrowSize", arrow}, {"Units", units}, {"VectorFont", vector},
        {"FontName", std::move(font)}, {"FontSize", size}, {"FontScale", scale}, {"FontWidth", width},
        {"ShowUnits", show}, {"Angle", angle}, {"ExternalRadius", external}, {"PointerMode", pointer},
        {"PointerText", std::move(label)}
    }};
    for (auto& field : body) fields.push_back(std::move(field));
    return {rows.append(type, *parent, "Dimension", fields), ends};
}

} // namespace diptrace::detail
