#pragma once

#include <cstdint>

namespace sortbench {

struct OpCounter {
    std::uint64_t comparisons = 0;
    std::uint64_t moves = 0;
    std::uint64_t allocations = 0;
    std::uint64_t max_recursion_depth = 0;

    constexpr void reset() noexcept {
        comparisons = 0;
        moves = 0;
        allocations = 0;
        max_recursion_depth = 0;
    }

    [[nodiscard]] constexpr bool operator==(const OpCounter&) const noexcept = default;
};

} // namespace sortbench
