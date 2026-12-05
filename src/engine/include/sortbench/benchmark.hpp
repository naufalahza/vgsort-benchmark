#pragma once

#include "sortbench/game.hpp"
#include "sortbench/op_counter.hpp"
#include "sortbench/perf_counters.hpp"
#include "sortbench/scenario.hpp"
#include "sortbench/sort_strategy.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace sortbench {

struct TimeStats {
    double median = 0.0;
    double p25 = 0.0;
    double p75 = 0.0;
};

struct SingleSortResult {
    std::vector<Game> sorted_data;
    std::uint64_t elapsed_ns = 0;
    OpCounter ops;
    std::optional<PerfSample> pmu;
    bool validated_sorted = false;
    std::uint64_t checksum = 0;
};

struct RawRepSample {
    std::string algorithm;
    std::string kind;
    std::string scenario;
    std::size_t n = 0;
    std::size_t rep = 0;
    std::uint64_t elapsed_ns = 0;
    OpCounter ops;
    std::optional<PerfSample> pmu;
    bool validated_sorted = false;
};

struct BenchResult {
    std::string algorithm;
    std::string kind;
    std::string scenario;
    std::size_t n = 0;
    TimeStats time_ns;
    OpCounter ops;
    std::optional<PerfSample> pmu;
    bool all_validated = true;
    std::vector<RawRepSample> raw_samples;
};

struct BenchmarkConfig {
    std::vector<ScenarioKind> scenarios = {
        ScenarioKind::Best,
        ScenarioKind::Average,
        ScenarioKind::Worst,
    };
    std::vector<std::size_t> sizes = {100, 200, 400, 600, 800, 1000};
    std::size_t reps = 31;
    std::size_t warmup_reps = 3;
    std::uint64_t seed = 42;
    std::size_t incremental_k = 5;
    PmuMode pmu_mode = PmuMode::Auto;
};

struct BenchmarkMeta {
    std::string cpu;
    std::string compiler;
    std::string flags;
    bool pmu = false;
    std::string pmu_reason;
    std::size_t reps = 31;
    std::uint64_t seed = 42;
};

struct BenchmarkReport {
    BenchmarkMeta meta;
    std::vector<BenchResult> results;
    std::vector<std::string> warnings;
};

[[nodiscard]] std::string detect_cpu_model();
[[nodiscard]] std::string detect_compiler_info();
[[nodiscard]] std::string detect_build_flags();
[[nodiscard]] TimeStats compute_time_stats(std::span<const std::uint64_t> samples_ns);

[[nodiscard]] SingleSortResult measure_single_sort(const SortStrategy& strategy,
                                                   std::vector<Game> data,
                                                   PerfCounterGroup* pmu = nullptr);

class BenchmarkHarness {
public:
    [[nodiscard]] BenchResult run_one(const SortStrategy& strategy, ScenarioKind scenario,
                                      std::size_t n, std::span<const Game> base_input,
                                      std::size_t warmup_reps, std::size_t reps,
                                      PerfCounterGroup* pmu = nullptr) const;

    [[nodiscard]] std::expected<BenchmarkReport, std::string>
    run(std::span<const SortStrategy* const> strategies, const ScenarioGenerator& generator,
        const BenchmarkConfig& config) const;
};

} // namespace sortbench
