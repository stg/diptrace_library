#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace diptrace::detail {

enum class EliGeometricLines { other, absent, single_empty };

struct EliSymbolDrawingRecord {
    std::size_t begin, end;
    std::size_t lines_begin, lines_end;
    std::int64_t type;
    EliGeometricLines lines;
    bool vacant;
};

struct EliSymbolDrawingLayout {
    std::size_t count_begin, count_end;
    std::vector<EliSymbolDrawingRecord> records;
};

// Diagnostic byte ranges in component and part order. No source ranges enter the model.
std::vector<EliSymbolDrawingLayout> eli_symbol_drawing_layouts(std::span<const std::uint8_t> data);

} // namespace diptrace::detail
