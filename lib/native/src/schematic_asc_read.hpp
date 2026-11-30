#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/model.hpp>

namespace diptrace::detail {

// Internal section entry point for checking the ASC importer as it is built.
// Capture the decoded document before whole-design normalization.
Document read_schematic_asc_sections(std::u16string_view input, const Diagnostics& diagnostics = {});

} // namespace diptrace::detail
