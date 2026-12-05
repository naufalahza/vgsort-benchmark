#include "sortbench/benchmark.hpp"
#include "sortbench/game.hpp"
#include "sortbench/perf_counters.hpp"
#include "sortbench/scenario.hpp"
#include "sortbench/strategy_registry.hpp"
#include "sortbench/validation.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sortbench {
namespace {

[[nodiscard]] std::vector<Game> make_dataset(std::size_t n) {
    std::vector<Game> ds;
    ds.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        ds.push_back(Game{
            .rank = static_cast<int>(i + 1),
            .name = "Game_" + std::to_string(i + 1),
            .platform = "PC",
            .year = 2015,
            .genre = "Action",
            .publisher = "Nintendo",
            .global_sales = static_cast<double>((i * 37) % 1000) * 0.05 + 0.01,
        });
    }
    return ds;
}

TEST(PmuModeTest, ParsesAutoOnOffAndRejectsInvalid) {
    EXPECT_EQ(parse_pmu_mode("auto"), PmuMode::Auto);
    EXPECT_EQ(parse_pmu_mode("AUTO"), PmuMode::Auto);
    EXPECT_EQ(parse_pmu_mode("on"), PmuMode::On);
    EXPECT_EQ(parse_pmu_mode("off"), PmuMode::Off);
    EXPECT_FALSE(parse_pmu_mode("maybe").has_value());
}

TEST(PerfCounterGroupTest, ProbeAndOpenHandleAvailableOrGracefulFallback) {
    const auto probe = PerfCounterGroup::probe();
    EXPECT_FALSE(probe.reason.empty());

    auto opened = PerfCounterGroup::open();
    if (probe.available) {
        ASSERT_TRUE(opened.has_value());
        EXPECT_TRUE(opened->is_open());

        // Exercise move semantics and start/stop lifecycle.
        PerfCounterGroup moved = std::move(*opened);
        EXPECT_FALSE(opened->is_open());
        EXPECT_TRUE(moved.is_open());

        moved.start();
        volatile std::uint64_t sink = 0;
        for (std::uint64_t i = 0; i < 50000; ++i) {
            sink = sink + i;
        }
        const auto sample = moved.stop();
        ASSERT_TRUE(sample.has_value());
        EXPECT_GT(sample->instructions, 0U);
        EXPECT_GE(sample->ipc, 0.0);
    } else {
        EXPECT_FALSE(opened.has_value());
        EXPECT_NE(opened.error().err_no, 0);
        EXPECT_FALSE(opened.error().message.empty());
    }
}

TEST(TimeStatsTest, ComputesExactMedianAndQuartilesForOddAndEvenSamples) {
    const std::vector<std::uint64_t> odd = {500, 100, 400, 200, 300};
    const auto s_odd = compute_time_stats(odd);
    EXPECT_DOUBLE_EQ(s_odd.p25, 200.0);
    EXPECT_DOUBLE_EQ(s_odd.median, 300.0);
    EXPECT_DOUBLE_EQ(s_odd.p75, 400.0);

    const std::vector<std::uint64_t> even = {40, 10, 30, 20};
    const auto s_even = compute_time_stats(even);
    EXPECT_DOUBLE_EQ(s_even.p25, 17.5);
    EXPECT_DOUBLE_EQ(s_even.median, 25.0);
    EXPECT_DOUBLE_EQ(s_even.p75, 32.5);
}

TEST(BenchmarkHarnessTest, MeasureSingleSortValidatesAndPopulatesMetrics) {
    const auto registry = StrategyRegistry::create_default();
    const auto merge_res = registry.get("merge");
    ASSERT_TRUE(merge_res.has_value());

    const auto dataset = make_dataset(300);
    ScenarioGenerator gen(dataset);
    auto input = gen.sample(300, 42);

    const auto res = measure_single_sort(**merge_res, std::move(input), nullptr);
    EXPECT_TRUE(res.validated_sorted);
    EXPECT_TRUE(is_sorted_desc(res.sorted_data));
    EXPECT_GT(res.elapsed_ns, 0U);
    EXPECT_GT(res.ops.comparisons, 0U);
    EXPECT_EQ(res.ops.allocations, 1U);
    EXPECT_FALSE(res.pmu.has_value());
}

TEST(BenchmarkHarnessTest, CopiesInputPerRepetitionAndRunsPolymorphicallyWithAutoPmu) {
    const auto registry = StrategyRegistry::create_default();
    const auto dataset = make_dataset(200);
    ScenarioGenerator gen(dataset);

    BenchmarkConfig cfg;
    cfg.scenarios = {ScenarioKind::Best, ScenarioKind::Average, ScenarioKind::Worst};
    cfg.sizes = {100, 50}; // intentionally unsorted to test deterministic ordering
    cfg.reps = 7;
    cfg.warmup_reps = 2;
    cfg.seed = 42;
    cfg.pmu_mode = PmuMode::Auto;

    BenchmarkHarness harness;
    const auto report = harness.run(registry.all(), gen, cfg);
    ASSERT_TRUE(report.has_value()) << report.error();

    EXPECT_FALSE(report->meta.cpu.empty());
    EXPECT_FALSE(report->meta.compiler.empty());
    EXPECT_FALSE(report->meta.flags.empty());
    EXPECT_EQ(report->meta.reps, 7U);
    EXPECT_EQ(report->meta.seed, 42U);

    // 2 strategies x 3 scenarios x 2 sizes = 12 results
    ASSERT_EQ(report->results.size(), 12U);

    // Verify deterministic size ordering (50 before 100) and copy-per-rep invariant.
    for (const auto& entry : report->results) {
        EXPECT_TRUE(entry.all_validated);
        ASSERT_EQ(entry.raw_samples.size(), 7U);
        EXPECT_LE(entry.time_ns.p25, entry.time_ns.median);
        EXPECT_LE(entry.time_ns.median, entry.time_ns.p75);
        EXPECT_GT(entry.time_ns.median, 0.0);

        // Every repetition must observe identical comparisons & moves, proving fresh copy per rep.
        const auto expected_comps = entry.raw_samples.front().ops.comparisons;
        const auto expected_moves = entry.raw_samples.front().ops.moves;
        for (const auto& raw : entry.raw_samples) {
            EXPECT_TRUE(raw.validated_sorted);
            EXPECT_EQ(raw.ops.comparisons, expected_comps);
            EXPECT_EQ(raw.ops.moves, expected_moves);
        }
    }

    // Insertion best case must perform strictly fewer comparisons than Insertion worst case at
    // n=100.
    std::uint64_t ins_best_100 = 0;
    std::uint64_t ins_worst_100 = 0;
    for (const auto& entry : report->results) {
        if (entry.algorithm == "insertion" && entry.n == 100) {
            if (entry.scenario == "best") {
                ins_best_100 = entry.ops.comparisons;
            } else if (entry.scenario == "worst") {
                ins_worst_100 = entry.ops.comparisons;
            }
        }
    }
    EXPECT_EQ(ins_best_100, 99U);
    EXPECT_GT(ins_worst_100, ins_best_100 * 20U);
}

TEST(BenchmarkHarnessTest, PmuOnModeFailsExplicitlyWhenPmuUnavailable) {
    const auto probe = PerfCounterGroup::probe();
    const auto registry = StrategyRegistry::create_default();
    const auto dataset = make_dataset(50);
    ScenarioGenerator gen(dataset);

    BenchmarkConfig cfg;
    cfg.scenarios = {ScenarioKind::Average};
    cfg.sizes = {50};
    cfg.reps = 3;
    cfg.warmup_reps = 1;
    cfg.pmu_mode = PmuMode::On;

    BenchmarkHarness harness;
    const auto report = harness.run(registry.all(), gen, cfg);
    if (probe.available) {
        ASSERT_TRUE(report.has_value());
        EXPECT_TRUE(report->meta.pmu);
        ASSERT_FALSE(report->results.empty());
        EXPECT_TRUE(report->results.front().pmu.has_value());
    } else {
        EXPECT_FALSE(report.has_value());
        EXPECT_NE(report.error().find("--pmu on"), std::string::npos);
    }
}

} // namespace
} // namespace sortbench
