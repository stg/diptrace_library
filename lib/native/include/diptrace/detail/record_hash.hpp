#pragma once

#include <diptrace/record.hpp>
#include <cstdint>
#include <functional>

namespace diptrace::detail {
struct RecordHash {
    std::size_t operator()(const Record& record) const noexcept {
        const auto identity = (std::uint64_t{record.slot_} << 32) | record.generation_;
        return std::hash<std::uint64_t>{}(identity) ^ std::hash<const void*>{}(record.store_.get());
    }
};
} // namespace diptrace::detail
