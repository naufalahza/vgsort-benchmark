#include "sortbench/merge_sort.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace sortbench {

void MergeSort::sort(std::span<Game> data, OpCounter& ops) const {
    ops.reset();
    if (data.size() <= 1) {
        return;
    }

    std::vector<Game> buffer(data.size());
    ++ops.allocations;

    sort_rec(data, buffer, 0, data.size(), 1, ops);
}

void MergeSort::sort_rec(std::span<Game> data, std::vector<Game>& buffer, std::size_t lo,
                         std::size_t hi, std::uint64_t depth, OpCounter& ops) {
    if (depth > ops.max_recursion_depth) {
        ops.max_recursion_depth = depth;
    }

    if (hi - lo <= 1) {
        return;
    }

    const std::size_t mid = lo + (hi - lo) / 2;
    sort_rec(data, buffer, lo, mid, depth + 1, ops);
    sort_rec(data, buffer, mid, hi, depth + 1, ops);
    merge(data, buffer, lo, mid, hi, ops);
}

void MergeSort::merge(std::span<Game> data, std::vector<Game>& buffer, std::size_t lo,
                      std::size_t mid, std::size_t hi, OpCounter& ops) {
    std::size_t l = lo;
    std::size_t r = mid;
    std::size_t k = lo;

    while (l < mid && r < hi) {
        ++ops.comparisons;
        // '>=' chooses left half first on ties (stable descending).
        if (data[l].global_sales >= data[r].global_sales) {
            buffer[k++] = std::move(data[l++]);
        } else {
            buffer[k++] = std::move(data[r++]);
        }
        ++ops.moves;
    }

    while (l < mid) {
        buffer[k++] = std::move(data[l++]);
        ++ops.moves;
    }

    while (r < hi) {
        buffer[k++] = std::move(data[r++]);
        ++ops.moves;
    }

    for (std::size_t idx = lo; idx < hi; ++idx) {
        data[idx] = std::move(buffer[idx]);
        ++ops.moves;
    }
}

} // namespace sortbench
