#pragma once

#include "sortbench/game.hpp"
#include "sortbench/op_counter.hpp"

#include <concepts>
#include <span>
#include <string_view>

namespace sortbench {

enum class AlgoKind {
    Iterative,
    Recursive,
};

[[nodiscard]] constexpr std::string_view to_string(AlgoKind kind) noexcept {
    switch (kind) {
    case AlgoKind::Iterative:
        return "iterative";
    case AlgoKind::Recursive:
        return "recursive";
    }
    return "unknown";
}

class SortStrategy {
public:
    virtual ~SortStrategy() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual AlgoKind kind() const noexcept = 0;
    virtual void sort(std::span<Game> data, OpCounter& ops) const = 0;
};

template <typename T>
concept SortAlgorithm = std::derived_from<T, SortStrategy> &&
                        requires(const T& algo, std::span<Game> data, OpCounter& ops) {
                            { algo.name() } noexcept -> std::convertible_to<std::string_view>;
                            { algo.kind() } noexcept -> std::same_as<AlgoKind>;
                            { algo.sort(data, ops) } -> std::same_as<void>;
                        };

} // namespace sortbench
