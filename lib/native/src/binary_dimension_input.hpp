#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/wire.hpp>

#include <array>

namespace diptrace::detail {

struct BinaryDimension {
    std::optional<LibraryImport::Node> dimension;
    std::array<LibraryEndpoint, 2> ends;
};

// Read the common property body after the owner's placement flags. Its
// callers own the version-specific interpretation of attachment selectors.
BinaryDimension read_binary_dimension(wire::Reader& input, LibraryImport& rows,
    std::optional<LibraryImport::Node> parent, std::string_view type, bool unicode,
    std::initializer_list<NamedValue> placement);

} // namespace diptrace::detail
