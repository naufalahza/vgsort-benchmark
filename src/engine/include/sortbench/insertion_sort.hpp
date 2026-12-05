#pragma once

#include "sortbench/sort_strategy.hpp"

namespace sortbench {

class InsertionSort final : public SortStrategy {
public:
    [[nodiscard]] std::string_view name() const noexcept override { return "insertion"; }
    [[nodiscard]] AlgoKind kind() const noexcept override { return AlgoKind::Iterative; }
    void sort(std::span<Game> data, OpCounter& ops) const override;
};

} // namespace sortbench
