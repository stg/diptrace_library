#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>

#include <array>
#include <functional>

namespace diptrace::detail {

enum class PcbDimensionTarget : std::int64_t {
    pad = 0, footprint_drawing = 1, hole = 2, trace = 3, pour = 4, drawing = 5,
    board_outline = 6, component = 7, panel = 8
};

// Adapters translate saved object/member keys to current identities. This pass
// interprets point selectors and implements the loading rules for missing targets.
using PcbDimensionLookup = std::function<std::optional<LibraryImport::Node>(
    PcbDimensionTarget, std::int64_t object, std::int64_t member)>;

// DIP and PCB ASC prepend a generated row to each placed footprint array.
std::int64_t pcb_dimension_stream_member(const Record&, std::string_view side, std::int64_t mode);

struct PcbDimensionImport {
    std::size_t detached = 0, unavailable = 0, removed = 0;

    bool bind(LibraryImport&, LibraryImport::Node board, LibraryImport::Node dimension,
        const std::array<LibraryEndpoint, 2>&, const PcbDimensionLookup&);
    bool bind_local(LibraryImport&, LibraryImport::Node dimension, const std::array<LibraryEndpoint, 2>&,
        const LocalFootprint&, std::string_view dimension_type, std::string_view drawing_type);
    void report(const Diagnostics&, std::string_view format) const;
};

} // namespace diptrace::detail
