#pragma once

#include "sortbench/game.hpp"

#include <cstddef>
#include <map>
#include <span>
#include <vector>

namespace sortbench {

[[nodiscard]] constexpr bool is_sorted_desc(std::span<const Game> data) noexcept {
    if (data.size() < 2) {
        return true;
    }
    for (std::size_t i = 1; i < data.size(); ++i) {
        if (data[i - 1].global_sales < data[i].global_sales) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] constexpr bool is_sorted_asc(std::span<const Game> data) noexcept {
    if (data.size() < 2) {
        return true;
    }
    for (std::size_t i = 1; i < data.size(); ++i) {
        if (data[i - 1].global_sales > data[i].global_sales) {
            return false;
        }
    }
    return true;
}

// Verifies that for every tie group (identical global_sales), the relative order of ranks
// in `sorted` matches their relative order in `original`, and that every element is preserved.
[[nodiscard]] inline bool is_stable_order_preserved(std::span<const Game> original,
                                                    std::span<const Game> sorted) {
    if (original.size() != sorted.size()) {
        return false;
    }
    std::map<double, std::vector<int>> expected_groups;
    for (const auto& g : original) {
        expected_groups[g.global_sales].push_back(g.rank);
    }

    std::map<double, std::vector<int>> actual_groups;
    for (const auto& g : sorted) {
        actual_groups[g.global_sales].push_back(g.rank);
    }

    return expected_groups == actual_groups;
}

// Verifies that within any adjacent equal global_sales run, rank is strictly increasing.
[[nodiscard]] constexpr bool
has_strictly_increasing_tie_ranks(std::span<const Game> sorted) noexcept {
    if (sorted.size() < 2) {
        return true;
    }
    for (std::size_t i = 1; i < sorted.size(); ++i) {
        if (sorted[i - 1].global_sales == sorted[i].global_sales &&
            sorted[i - 1].rank >= sorted[i].rank) {
            return false;
        }
    }
    return true;
}

} // namespace sortbench
