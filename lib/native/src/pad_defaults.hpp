#pragma once

#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

bool matches_pad_defaults(LibraryImport&, LibraryImport::Node pattern, LibraryImport::Node pad,
    std::string_view pattern_type, std::string_view pad_type, bool mirrored,
    std::optional<double> style_drill = {});

} // namespace diptrace::detail
