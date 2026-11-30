#pragma once

#include <diptrace/conversion.hpp>
#include <cstdint>

namespace diptrace {
class Document;
namespace detail {

enum class DchOutputExtent { header, placed_components, base, cache, common, drawings, project, complete };

// Development entry point for comparing individual sections as well as
// complete output. Public file operations use the complete extent.
[[nodiscard]] std::vector<std::uint8_t> write_dch_prefix(
    const Document& document, DchOutputExtent extent, std::optional<int> version = {}, const Diagnostics& diagnostics = {});

} // namespace detail
} // namespace diptrace
