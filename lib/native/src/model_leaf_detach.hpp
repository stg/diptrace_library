#pragma once

#include <diptrace/record.hpp>

namespace diptrace::detail {

struct LeafDetach {
    // The caller preflights domain rules for the resulting collections. This
    // commits unique, unlinked leaves in zero-minimum homogeneous collections.
    static void apply(std::span<const Record> leaves);
};

} // namespace diptrace::detail
