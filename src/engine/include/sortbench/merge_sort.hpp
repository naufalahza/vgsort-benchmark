#pragma once

#include "sortbench/sort_strategy.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sortbench {

class MergeSort final : public SortStrategy {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "merge"; }
    [[nodiscard]] AlgoKind kind() const noexcept override { return AlgoKind::Recursive; }
    void sort(std::span<Game> data, OpCounter& ops) const override;

private:
    static void sort_rec(std::span<Game> data, std::vector<Game>& buffer, std::size_t lo,
                         std::size_t hi, std::uint64_t depth, OpCounter& ops);
    static void merge(std::span<Game> data, std::vector<Game>& buffer, std::size_t lo,
                      std::size_t mid, std::size_t hi, OpCounter& ops);
};

} // namespace sortbench
