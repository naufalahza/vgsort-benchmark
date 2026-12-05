#include "sortbench/game.hpp"
#include "sortbench/insertion_sort.hpp"
#include "sortbench/merge_sort.hpp"
#include "sortbench/op_counter.hpp"
#include "sortbench/sort_strategy.hpp"
#include "sortbench/strategy_registry.hpp"
#include "sortbench/validation.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace sortbench {
namespace {

static_assert(SortAlgorithm<InsertionSort>);
static_assert(SortAlgorithm<MergeSort>);

[[nodiscard]] Game make_game(int rank, double sales, std::string genre = "Action",
                             std::string publisher = "Nintendo") {
    return Game{
        .rank = rank,
        .name = "Game_" + std::to_string(rank),
        .platform = "PC",
        .year = 2010,
        .genre = std::move(genre),
        .publisher = std::move(publisher),
        .global_sales = sales,
    };
}

[[nodiscard]] std::vector<Game> make_random_games_with_ties(std::size_t n, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    // Restrict sales values to 25 buckets so ties occur frequently.
    std::uniform_int_distribution<int> bucket(1, 25);

    std::vector<Game> games;
    games.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double sales = static_cast<double>(bucket(rng)) * 0.25;
        games.push_back(make_game(static_cast<int>(i + 1), sales));
    }
    return games;
}

template <typename StrategyT> class SortStrategyTypedTest : public ::testing::Test {
protected:
    StrategyT strategy;
};

using SortStrategies = ::testing::Types<InsertionSort, MergeSort>;
TYPED_TEST_SUITE(SortStrategyTypedTest, SortStrategies);

TYPED_TEST(SortStrategyTypedTest, HandlesEmptyInput) {
    std::vector<Game> data;
    OpCounter ops;
    this->strategy.sort(data, ops);

    EXPECT_TRUE(data.empty());
    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_EQ(ops.comparisons, 0U);
    EXPECT_EQ(ops.moves, 0U);
    EXPECT_EQ(ops.allocations, 0U);
    EXPECT_EQ(ops.max_recursion_depth, 0U);
}

TYPED_TEST(SortStrategyTypedTest, HandlesSingleElement) {
    std::vector<Game> data;
    data.push_back(make_game(1, 12.5));
    OpCounter ops;
    this->strategy.sort(data, ops);

    ASSERT_EQ(data.size(), 1U);
    EXPECT_EQ(data[0].rank, 1);
    EXPECT_DOUBLE_EQ(data[0].global_sales, 12.5);
    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_EQ(ops.comparisons, 0U);
}

TYPED_TEST(SortStrategyTypedTest, HandlesTwoElementsSortedAndReversed) {
    {
        std::vector<Game> data = {make_game(1, 10.0), make_game(2, 5.0)};
        const auto original = data;
        OpCounter ops;
        this->strategy.sort(data, ops);

        EXPECT_TRUE(is_sorted_desc(data));
        EXPECT_TRUE(is_stable_order_preserved(original, data));
        EXPECT_EQ(data[0].rank, 1);
        EXPECT_EQ(data[1].rank, 2);
    }
    {
        std::vector<Game> data = {make_game(1, 5.0), make_game(2, 10.0)};
        const auto original = data;
        OpCounter ops;
        this->strategy.sort(data, ops);

        EXPECT_TRUE(is_sorted_desc(data));
        EXPECT_TRUE(is_stable_order_preserved(original, data));
        EXPECT_EQ(data[0].rank, 2);
        EXPECT_EQ(data[1].rank, 1);
    }
}

TYPED_TEST(SortStrategyTypedTest, AllEqualSalesPreservesStability) {
    std::vector<Game> data = {
        make_game(1, 1.5), make_game(2, 1.5), make_game(3, 1.5),
        make_game(4, 1.5), make_game(5, 1.5),
    };
    const auto original = data;
    OpCounter ops;
    this->strategy.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_TRUE(has_strictly_increasing_tie_ranks(data));
    EXPECT_TRUE(is_stable_order_preserved(original, data));
    for (std::size_t i = 0; i < data.size(); ++i) {
        EXPECT_EQ(data[i].rank, static_cast<int>(i + 1));
    }
}

TYPED_TEST(SortStrategyTypedTest, InterleavedDuplicateSalesPreservesStability) {
    std::vector<Game> data = {
        make_game(1, 2.0), make_game(2, 5.0), make_game(3, 2.0), make_game(4, 8.0),
        make_game(5, 5.0), make_game(6, 2.0), make_game(7, 8.0), make_game(8, 1.0),
    };
    const auto original = data;
    OpCounter ops;
    this->strategy.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_TRUE(has_strictly_increasing_tie_ranks(data));
    EXPECT_TRUE(is_stable_order_preserved(original, data));

    const std::vector<int> expected_ranks = {4, 7, 2, 5, 1, 3, 6, 8};
    ASSERT_EQ(data.size(), expected_ranks.size());
    for (std::size_t i = 0; i < data.size(); ++i) {
        EXPECT_EQ(data[i].rank, expected_ranks[i]);
    }
}

TYPED_TEST(SortStrategyTypedTest, SortsAlreadyDescendingAndReversedAscending) {
    constexpr std::size_t kSize = 64;
    std::vector<Game> desc;
    std::vector<Game> asc;
    desc.reserve(kSize);
    asc.reserve(kSize);
    for (std::size_t i = 0; i < kSize; ++i) {
        desc.push_back(make_game(static_cast<int>(i + 1), static_cast<double>(kSize - i)));
        asc.push_back(make_game(static_cast<int>(i + 1), static_cast<double>(i + 1)));
    }

    const auto desc_orig = desc;
    const auto asc_orig = asc;
    OpCounter ops;

    this->strategy.sort(desc, ops);
    EXPECT_TRUE(is_sorted_desc(desc));
    EXPECT_TRUE(is_stable_order_preserved(desc_orig, desc));

    this->strategy.sort(asc, ops);
    EXPECT_TRUE(is_sorted_desc(asc));
    EXPECT_TRUE(is_stable_order_preserved(asc_orig, asc));
}

TYPED_TEST(SortStrategyTypedTest, SortsMediumRandomWithTies500) {
    auto data = make_random_games_with_ties(500, 42);
    const auto original = data;
    OpCounter ops;

    this->strategy.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_TRUE(has_strictly_increasing_tie_ranks(data));
    EXPECT_TRUE(is_stable_order_preserved(original, data));
    EXPECT_GT(ops.comparisons, 0U);
    EXPECT_GT(ops.moves, 0U);
}

TYPED_TEST(SortStrategyTypedTest, ResetsOpCounterOnSubsequentCalls) {
    auto data1 = make_random_games_with_ties(50, 7);
    auto data2 = data1;

    OpCounter ops1;
    this->strategy.sort(data1, ops1);

    OpCounter reused = ops1;
    this->strategy.sort(data2, reused);

    EXPECT_EQ(reused, ops1);
}

TEST(SortParityTest, InsertionAndMergeProduceIdenticalStableOutput) {
    auto data_insertion = make_random_games_with_ties(500, 2026);
    auto data_merge = data_insertion;

    InsertionSort insertion;
    MergeSort merge;
    OpCounter ops_ins;
    OpCounter ops_mrg;

    insertion.sort(data_insertion, ops_ins);
    merge.sort(data_merge, ops_mrg);

    EXPECT_TRUE(is_sorted_desc(data_insertion));
    EXPECT_TRUE(is_sorted_desc(data_merge));
    EXPECT_EQ(data_insertion, data_merge);
}

TEST(OpCounterAccuracyTest, InsertionSortBestCaseCountsExactLinearComparisons) {
    constexpr std::size_t kN = 20;
    std::vector<Game> data;
    data.reserve(kN);
    for (std::size_t i = 0; i < kN; ++i) {
        data.push_back(make_game(static_cast<int>(i + 1), static_cast<double>(kN - i)));
    }

    InsertionSort insertion;
    OpCounter ops;
    insertion.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_EQ(ops.comparisons, kN - 1);
    EXPECT_EQ(ops.moves, 2 * (kN - 1));
    EXPECT_EQ(ops.allocations, 0U);
    EXPECT_EQ(ops.max_recursion_depth, 0U);
}

TEST(OpCounterAccuracyTest, InsertionSortWorstCaseCountsExactQuadraticComparisons) {
    constexpr std::size_t kN = 20;
    std::vector<Game> data;
    data.reserve(kN);
    for (std::size_t i = 0; i < kN; ++i) {
        data.push_back(make_game(static_cast<int>(i + 1), static_cast<double>(i + 1)));
    }

    InsertionSort insertion;
    OpCounter ops;
    insertion.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_EQ(ops.comparisons, kN * (kN - 1) / 2);
    EXPECT_EQ(ops.allocations, 0U);
    EXPECT_EQ(ops.max_recursion_depth, 0U);
}

TEST(OpCounterAccuracyTest, MergeSortReportsSingleBufferAndLogarithmicDepth) {
    constexpr std::size_t kN = 100;
    auto data = make_random_games_with_ties(kN, 99);

    MergeSort merge;
    OpCounter ops;
    merge.sort(data, ops);

    EXPECT_TRUE(is_sorted_desc(data));
    EXPECT_EQ(ops.allocations, 1U);
    const auto expected_depth = static_cast<std::uint64_t>(std::ceil(std::log2(kN))) + 1;
    EXPECT_EQ(ops.max_recursion_depth, expected_depth);
    EXPECT_GT(ops.comparisons, 0U);
    EXPECT_LE(ops.comparisons,
              kN * static_cast<std::uint64_t>(std::ceil(std::log2(static_cast<double>(kN)))));
}

TEST(StrategyRegistryTest, DefaultRegistryResolvesAndSwapsStrategiesPolymorphically) {
    const auto registry = StrategyRegistry::create_default();
    EXPECT_EQ(registry.size(), 2U);
    EXPECT_EQ(registry.items().size(), 2U);

    const auto ins = registry.get("insertion");
    ASSERT_TRUE(ins.has_value());
    EXPECT_EQ((*ins)->name(), "insertion");
    EXPECT_EQ((*ins)->kind(), AlgoKind::Iterative);

    const auto mrg = registry.get("merge");
    ASSERT_TRUE(mrg.has_value());
    EXPECT_EQ((*mrg)->name(), "merge");
    EXPECT_EQ((*mrg)->kind(), AlgoKind::Recursive);

    const auto missing = registry.get("quicksort");
    EXPECT_FALSE(missing.has_value());

    const auto base = make_random_games_with_ties(60, 123);
    std::vector<std::vector<Game>> outputs;
    for (const SortStrategy* strategy : registry.all()) {
        auto buf = base;
        OpCounter ops;
        strategy->sort(buf, ops);
        EXPECT_TRUE(is_sorted_desc(buf));
        outputs.push_back(std::move(buf));
    }
    ASSERT_EQ(outputs.size(), 2U);
    EXPECT_EQ(outputs[0], outputs[1]);
}

} // namespace
} // namespace sortbench
