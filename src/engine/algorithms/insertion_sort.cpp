#include "sortbench/insertion_sort.hpp"

#include <cstddef>
#include <utility>

namespace sortbench {

void InsertionSort::sort(std::span<Game> data, OpCounter& ops) const {
    ops.reset();
    if (data.size() <= 1) {
        return;
    }

    for (std::size_t i = 1; i < data.size(); ++i) {
        Game key = std::move(data[i]);
        ++ops.moves;

        std::size_t j = i;
        while (j > 0) {
            ++ops.comparisons;
            // Strict '<' preserves relative order of equal global_sales (stable descending).
            if (data[j - 1].global_sales < key.global_sales) {
                data[j] = std::move(data[j - 1]);
                ++ops.moves;
                --j;
            } else {
                break;
            }
        }

        data[j] = std::move(key);
        ++ops.moves;
    }
}

} // namespace sortbench
