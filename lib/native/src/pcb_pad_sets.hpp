#pragma once

#include <cstddef>
#include <numeric>
#include <utility>
#include <vector>

namespace diptrace::detail {

// Equal pad labels and explicit pairs define the same partition in every
// PCB format. A self-pair still marks a single pad as participating.
class PcbPadSets {
public:
    explicit PcbPadSets(std::size_t count) : parents_(count), sizes_(count, 1), used_(count) {
        std::iota(parents_.begin(), parents_.end(), std::size_t{0});
    }

    std::size_t root(std::size_t pad) {
        while (parents_[pad] != pad) {
            parents_[pad] = parents_[parents_[pad]];
            pad = parents_[pad];
        }
        return pad;
    }

    void join(std::size_t first, std::size_t second) {
        used_[first] = used_[second] = true;
        first = root(first);
        second = root(second);
        if (first == second) return;
        if (sizes_[first] < sizes_[second]) std::swap(first, second);
        parents_[second] = first;
        sizes_[first] += sizes_[second];
    }

    [[nodiscard]] std::size_t size(std::size_t group) const { return used_[group] ? sizes_[group] : 0; }

private:
    std::vector<std::size_t> parents_, sizes_;
    std::vector<bool> used_;
};

} // namespace diptrace::detail
