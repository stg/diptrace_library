#pragma once

#include <cstddef>
#include <cstdint>

namespace diptrace::detail {

// Saved PCB symbols may carry group zero with an empty group table. It
// selects nothing and is retained in both DIP and DIPXML.
inline bool empty_cached_symbol_group(bool symbol, std::size_t groups, std::int64_t key) {
    return symbol && groups == 0 && key == 0;
}

} // namespace diptrace::detail
