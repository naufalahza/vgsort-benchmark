#include "sortbench/scenario.hpp"

#include "sortbench/merge_sort.hpp"
#include "sortbench/op_counter.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L
#include <generator>
#endif

namespace sortbench {

namespace {

[[nodiscard]] bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (const auto [ca, cb] : std::views::zip(a, b)) {
        if (std::tolower(static_cast<unsigned char>(ca)) !=
            std::tolower(static_cast<unsigned char>(cb))) {
            return false;
        }
    }
    return true;
}

#if defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L
std::generator<Game> bootstrap_stream(std::span<const Game> dataset, std::size_t n,
                                      std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<std::size_t> dist(0, dataset.size() - 1);
    for (std::size_t i = 0; i < n; ++i) {
        co_yield dataset[dist(rng)];
    }
}
#endif

} // namespace

std::expected<ScenarioKind, std::string> parse_scenario_kind(std::string_view text) {
    if (iequals_ascii(text, "best") || iequals_ascii(text, "nearly_sorted")) {
        return ScenarioKind::Best;
    }
    if (iequals_ascii(text, "average") || iequals_ascii(text, "random")) {
        return ScenarioKind::Average;
    }
    if (iequals_ascii(text, "worst") || iequals_ascii(text, "reversed")) {
        return ScenarioKind::Worst;
    }
    if (iequals_ascii(text, "incremental")) {
        return ScenarioKind::Incremental;
    }
    return std::unexpected("Unknown scenario: '" + std::string{text} +
                           "' (expected best|average|worst|incremental)");
}

std::vector<Game> filter_games(std::span<const Game> dataset, const FilterOptions& filter) {
    std::vector<Game> filtered;
    filtered.reserve(dataset.size());

    for (const auto& game : dataset) {
        if (filter.genre.has_value() && !filter.genre->empty() &&
            !iequals_ascii(game.genre, *filter.genre)) {
            continue;
        }
        if (filter.publisher.has_value() && !filter.publisher->empty() &&
            !iequals_ascii(game.publisher, *filter.publisher)) {
            continue;
        }
        filtered.push_back(game);
    }

    return filtered;
}

std::vector<Game> ScenarioGenerator::sample(std::size_t n, std::uint64_t seed) const {
    std::vector<Game> result;
    if (dataset_.empty() || n == 0) {
        return result;
    }

    result.reserve(n);

    if (n <= dataset_.size()) {
        std::vector<std::size_t> indices(dataset_.size());
        std::iota(indices.begin(), indices.end(), std::size_t{0});

        std::mt19937_64 rng(seed);
        for (std::size_t i = 0; i < n; ++i) {
            std::uniform_int_distribution<std::size_t> dist(i, indices.size() - 1);
            const std::size_t pick = dist(rng);
            std::swap(indices[i], indices[pick]);
            result.push_back(dataset_[indices[i]]);
        }
        return result;
    }

    // Bootstrap sampling when n > dataset_.size().
#if defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L
    for (Game g : bootstrap_stream(dataset_, n, seed)) {
        result.push_back(std::move(g));
    }
#else
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<std::size_t> dist(0, dataset_.size() - 1);
    for (std::size_t i = 0; i < n; ++i) {
        result.push_back(dataset_[dist(rng)]);
    }
#endif

    return result;
}

std::vector<Game> ScenarioGenerator::nearly_sorted(std::size_t n, std::size_t k_new,
                                                   std::uint64_t seed) const {
    auto data = sample(n, seed);
    if (data.size() <= 1) {
        return data;
    }

    const std::size_t k = std::min(k_new, data.size());
    const std::size_t sorted_prefix = data.size() - k;

    if (sorted_prefix > 1) {
        MergeSort sorter;
        OpCounter unused_ops;
        sorter.sort(std::span{data}.subspan(0, sorted_prefix), unused_ops);
    }

    return data;
}

std::vector<Game> ScenarioGenerator::reversed(std::size_t n, std::uint64_t seed) const {
    auto data = sample(n, seed);
    if (data.size() <= 1) {
        return data;
    }

    MergeSort sorter;
    OpCounter unused_ops;
    sorter.sort(data, unused_ops);

    // Reverse descending -> ascending (worst case for descending Insertion Sort).
    const std::size_t sz = data.size();
    for (std::size_t i = 0; i < sz / 2; ++i) {
        std::swap(data[i], data[sz - 1 - i]);
    }

    return data;
}

std::vector<Game> ScenarioGenerator::incremental(std::size_t n, std::size_t m_new,
                                                 std::uint64_t seed) const {
    return nearly_sorted(n, m_new, seed);
}

std::vector<Game> ScenarioGenerator::generate(ScenarioKind kind, std::size_t n, std::uint64_t seed,
                                              std::size_t incremental_k) const {
    switch (kind) {
    case ScenarioKind::Best:
        return nearly_sorted(n, 0, seed);
    case ScenarioKind::Average:
        return sample(n, seed);
    case ScenarioKind::Worst:
        return reversed(n, seed);
    case ScenarioKind::Incremental:
        return incremental(n, incremental_k, seed);
    }
    return sample(n, seed);
}

} // namespace sortbench
