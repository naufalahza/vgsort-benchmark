#pragma once

#include "sortbench/game.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sortbench {

enum class ScenarioKind {
    Best,
    Average,
    Worst,
    Incremental,
};

[[nodiscard]] constexpr std::string_view to_string(ScenarioKind kind) noexcept {
    switch (kind) {
    case ScenarioKind::Best:
        return "best";
    case ScenarioKind::Average:
        return "average";
    case ScenarioKind::Worst:
        return "worst";
    case ScenarioKind::Incremental:
        return "incremental";
    }
    return "unknown";
}

[[nodiscard]] std::expected<ScenarioKind, std::string> parse_scenario_kind(std::string_view text);

struct FilterOptions {
    std::optional<std::string> genre;
    std::optional<std::string> publisher;
};

[[nodiscard]] std::vector<Game> filter_games(std::span<const Game> dataset,
                                             const FilterOptions& filter);

class ScenarioGenerator {
public:
    explicit ScenarioGenerator(std::span<const Game> dataset) : dataset_(dataset) {}

    [[nodiscard]] std::vector<Game> sample(std::size_t n, std::uint64_t seed) const;
    [[nodiscard]] std::vector<Game> nearly_sorted(std::size_t n, std::size_t k_new,
                                                  std::uint64_t seed) const;
    [[nodiscard]] std::vector<Game> reversed(std::size_t n, std::uint64_t seed) const;
    [[nodiscard]] std::vector<Game> incremental(std::size_t n, std::size_t m_new,
                                                std::uint64_t seed) const;

    [[nodiscard]] std::vector<Game> generate(ScenarioKind kind, std::size_t n, std::uint64_t seed,
                                             std::size_t incremental_k = 5) const;

private:
    std::span<const Game> dataset_;
};

} // namespace sortbench
