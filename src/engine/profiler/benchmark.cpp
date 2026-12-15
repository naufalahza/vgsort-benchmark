#include "sortbench/benchmark.hpp"

#include "sortbench/validation.hpp"

#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#include <intrin.h>
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <cpuid.h>
#endif
#endif

namespace sortbench {

namespace {

// Volatile sink used strictly OUTSIDE the timed region to prevent dead-code elimination.
volatile std::uint64_t g_dce_sink = 0;

[[nodiscard]] std::uint64_t compute_checksum(std::span<const Game> data) noexcept {
    std::uint64_t acc = 14695981039346656037ULL;
    for (const auto [idx, game] : std::views::enumerate(data)) {
        const auto bits = std::bit_cast<std::uint64_t>(game.global_sales);
        acc ^= bits + static_cast<std::uint64_t>(game.rank) + static_cast<std::uint64_t>(idx);
        acc *= 1099511628211ULL;
    }
    return acc;
}

// Local manual insertion ordering on small scalar arrays (e.g. R=31 timing samples)
// to compute exact percentiles without invoking any standard library ordering routine.
template <typename T> void order_scalars_asc(std::span<T> values) noexcept {
    for (std::size_t i = 1; i < values.size(); ++i) {
        const T key = values[i];
        std::size_t j = i;
        while (j > 0 && values[j - 1] > key) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = key;
    }
}

[[nodiscard]] double percentile_from_ordered(std::span<const double> ordered,
                                             double quantile) noexcept {
    if (ordered.empty()) {
        return 0.0;
    }
    if (ordered.size() == 1) {
        return ordered[0];
    }
    const double pos = quantile * static_cast<double>(ordered.size() - 1);
    const auto lo = static_cast<std::size_t>(std::floor(pos));
    const auto hi = static_cast<std::size_t>(std::ceil(pos));
    const double frac = pos - static_cast<double>(lo);
    return ordered[lo] + frac * (ordered[hi] - ordered[lo]);
}

[[nodiscard]] std::uint64_t median_u64(std::vector<std::uint64_t> values) noexcept {
    if (values.empty()) {
        return 0;
    }
    order_scalars_asc(std::span<std::uint64_t>{values});
    const std::size_t mid = values.size() / 2;
    if (values.size() % 2 == 1) {
        return values[mid];
    }
    return (values[mid - 1] + values[mid]) / 2;
}

[[nodiscard]] PerfSample aggregate_pmu_median(std::span<const PerfSample> samples) {
    PerfSample out;
    if (samples.empty()) {
        return out;
    }

    std::vector<std::uint64_t> cycles;
    std::vector<std::uint64_t> instructions;
    std::vector<std::uint64_t> llc_misses;
    std::vector<std::uint64_t> branch_misses;
    cycles.reserve(samples.size());
    instructions.reserve(samples.size());
    llc_misses.reserve(samples.size());
    branch_misses.reserve(samples.size());

    for (const auto& s : samples) {
        cycles.push_back(s.cycles);
        instructions.push_back(s.instructions);
        llc_misses.push_back(s.llc_misses);
        branch_misses.push_back(s.branch_misses);
    }

    out.cycles = median_u64(std::move(cycles));
    out.instructions = median_u64(std::move(instructions));
    out.llc_misses = median_u64(std::move(llc_misses));
    out.branch_misses = median_u64(std::move(branch_misses));
    out.ipc = out.cycles > 0
                  ? static_cast<double>(out.instructions) / static_cast<double>(out.cycles)
                  : 0.0;
    return out;
}

[[nodiscard]] std::string_view trim_spaces(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
        sv.remove_suffix(1);
    }
    return sv;
}

} // namespace

std::string detect_cpu_model() {
#if defined(__linux__)
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.starts_with("model name") || line.starts_with("Hardware") ||
            line.starts_with("Model")) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                const auto val = trim_spaces(std::string_view{line}.substr(colon + 1));
                if (!val.empty()) {
                    return std::string{val};
                }
            }
        }
    }
#elif defined(_WIN32)
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    int regs[4] = {0, 0, 0, 0};
    __cpuid(regs, static_cast<int>(0x80000000U));
    const auto max_ext = static_cast<unsigned int>(regs[0]);
    if (max_ext >= 0x80000004U) {
        char brand[49]{};
        for (unsigned int i = 0; i < 3; ++i) {
            __cpuid(regs, static_cast<int>(0x80000002U + i));
            std::memcpy(brand + (i * 16U), regs, 16U);
        }
        const auto val = trim_spaces(std::string_view{brand});
        if (!val.empty()) {
            return std::string{val};
        }
    }
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    unsigned int eax = 0;
    unsigned int ebx = 0;
    unsigned int ecx = 0;
    unsigned int edx = 0;
    if (__get_cpuid(0x80000000U, &eax, &ebx, &ecx, &edx) && eax >= 0x80000004U) {
        char brand[49]{};
        for (unsigned int i = 0; i < 3; ++i) {
            __get_cpuid(0x80000002U + i, &eax, &ebx, &ecx, &edx);
            const unsigned int chunk[4] = {eax, ebx, ecx, edx};
            std::memcpy(brand + (i * 16U), chunk, 16U);
        }
        const auto val = trim_spaces(std::string_view{brand});
        if (!val.empty()) {
            return std::string{val};
        }
    }
#endif
    char env_buf[256]{};
    const DWORD len = GetEnvironmentVariableA("PROCESSOR_IDENTIFIER", env_buf, sizeof(env_buf));
    if (len > 0 && len < sizeof(env_buf)) {
        const auto val = trim_spaces(std::string_view{env_buf, len});
        if (!val.empty()) {
            return std::string{val};
        }
    }
#endif
    return "unknown";
}

std::string detect_compiler_info() {
#if defined(__clang__) && defined(_MSC_VER)
    return "clang-cl " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) +
           "." + std::to_string(__clang_patchlevel__);
#elif defined(__clang__)
    return "clang++ " + std::to_string(__clang_major__) + "." + std::to_string(__clang_minor__) +
           "." + std::to_string(__clang_patchlevel__);
#elif defined(__GNUC__)
    return "g++ " + std::to_string(__GNUC__) + "." + std::to_string(__GNUC_MINOR__) + "." +
           std::to_string(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_FULL_VER / 10000000) + "." +
           std::to_string((_MSC_FULL_VER / 100000) % 100) + "." +
           std::to_string(_MSC_FULL_VER % 100000);
#else
    return "unknown";
#endif
}

std::string detect_build_flags() {
#if defined(SORTBENCH_BUILD_FLAGS)
    std::string flags{SORTBENCH_BUILD_FLAGS};
    if (!flags.empty()) {
        return flags;
    }
#endif
#if defined(NDEBUG)
    return "Release";
#else
    return "Debug";
#endif
}

TimeStats compute_time_stats(std::span<const std::uint64_t> samples_ns) {
    if (samples_ns.empty()) {
        return TimeStats{};
    }

    std::vector<double> ordered;
    ordered.reserve(samples_ns.size());
    for (const auto ns : samples_ns) {
        ordered.push_back(static_cast<double>(ns));
    }
    order_scalars_asc(std::span<double>{ordered});

    return TimeStats{
        .median = percentile_from_ordered(ordered, 0.50),
        .p25 = percentile_from_ordered(ordered, 0.25),
        .p75 = percentile_from_ordered(ordered, 0.75),
    };
}

SingleSortResult measure_single_sort(const SortStrategy& strategy, std::vector<Game> data,
                                     PerfCounterGroup* pmu) {
    SingleSortResult out;
    OpCounter ops;

    if (pmu != nullptr && pmu->is_open()) {
        pmu->start();
    }

    const auto t0 = std::chrono::steady_clock::now();
    strategy.sort(data, ops);
    const auto t1 = std::chrono::steady_clock::now();

    if (pmu != nullptr && pmu->is_open()) {
        auto perf_res = pmu->stop();
        if (perf_res.has_value()) {
            out.pmu = *perf_res;
        }
    }

    out.elapsed_ns = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
    out.ops = ops;
    out.validated_sorted = is_sorted_desc(data);
    out.checksum = compute_checksum(data);
    g_dce_sink = g_dce_sink ^ out.checksum;
    out.sorted_data = std::move(data);
    return out;
}

BenchResult BenchmarkHarness::run_one(const SortStrategy& strategy, ScenarioKind scenario,
                                      std::size_t n, std::span<const Game> base_input,
                                      std::size_t warmup_reps, std::size_t reps,
                                      PerfCounterGroup* pmu) const {
    BenchResult result;
    result.algorithm = std::string{strategy.name()};
    result.kind = std::string{to_string(strategy.kind())};
    result.scenario = std::string{to_string(scenario)};
    result.n = n;

    // Warm-up repetitions (not recorded). Input is deep-copied outside the timed region.
    std::vector<Game> work_buf;
    work_buf.reserve(base_input.size());
    for (std::size_t w = 0; w < warmup_reps; ++w) {
        work_buf.assign(base_input.begin(), base_input.end());
        OpCounter warmup_ops;
        strategy.sort(work_buf, warmup_ops);
        g_dce_sink = g_dce_sink ^ compute_checksum(work_buf);
    }

    result.raw_samples.reserve(reps);
    std::vector<std::uint64_t> times_ns;
    times_ns.reserve(reps);
    std::vector<PerfSample> pmu_samples;
    pmu_samples.reserve(reps);

    for (std::size_t r = 0; r < reps; ++r) {
        // Deep-copy input outside timer so every repetition sorts identical unsorted input.
        work_buf.assign(base_input.begin(), base_input.end());
        OpCounter ops;

        if (pmu != nullptr && pmu->is_open()) {
            pmu->start();
        }

        const auto t0 = std::chrono::steady_clock::now();
        strategy.sort(work_buf, ops);
        const auto t1 = std::chrono::steady_clock::now();

        std::optional<PerfSample> perf_sample;
        if (pmu != nullptr && pmu->is_open()) {
            auto stopped = pmu->stop();
            if (stopped.has_value()) {
                perf_sample = *stopped;
                pmu_samples.push_back(*stopped);
            }
        }

        const auto elapsed_ns = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        const bool valid = is_sorted_desc(work_buf);
        g_dce_sink = g_dce_sink ^ compute_checksum(work_buf);

        if (!valid) {
            result.all_validated = false;
        }

        if (r == 0) {
            result.ops = ops;
        }

        times_ns.push_back(elapsed_ns);
        result.raw_samples.push_back(RawRepSample{
            .algorithm = result.algorithm,
            .kind = result.kind,
            .scenario = result.scenario,
            .n = n,
            .rep = r + 1,
            .elapsed_ns = elapsed_ns,
            .ops = ops,
            .pmu = perf_sample,
            .validated_sorted = valid,
        });
    }

    result.time_ns = compute_time_stats(times_ns);
    if (!pmu_samples.empty()) {
        result.pmu = aggregate_pmu_median(pmu_samples);
    }

    return result;
}

std::expected<BenchmarkReport, std::string>
BenchmarkHarness::run(std::span<const SortStrategy* const> strategies,
                      const ScenarioGenerator& generator, const BenchmarkConfig& config) const {
    if (strategies.empty()) {
        return std::unexpected("No sorting strategies provided to BenchmarkHarness");
    }
    if (config.reps == 0) {
        return std::unexpected("Benchmark repetitions (--reps) must be >= 1");
    }

    BenchmarkReport report;
    report.meta.cpu = detect_cpu_model();
    report.meta.compiler = detect_compiler_info();
    report.meta.flags = detect_build_flags();
    report.meta.reps = config.reps;
    report.meta.seed = config.seed;

    std::optional<PerfCounterGroup> pmu_group;
    switch (config.pmu_mode) {
    case PmuMode::Off:
        report.meta.pmu = false;
        report.meta.pmu_reason = "disabled by --pmu off";
        break;
    case PmuMode::Auto: {
        auto opened = PerfCounterGroup::open();
        if (opened.has_value()) {
            pmu_group.emplace(std::move(*opened));
            report.meta.pmu = true;
            report.meta.pmu_reason = "ok";
        } else {
            report.meta.pmu = false;
            report.meta.pmu_reason = opened.error().message;
            report.warnings.push_back("PMU unavailable (graceful fallback to timer+OpCounter): " +
                                      opened.error().message);
        }
        break;
    }
    case PmuMode::On: {
        auto opened = PerfCounterGroup::open();
        if (!opened.has_value()) {
            return std::unexpected("PMU required (--pmu on) but unavailable: " +
                                   opened.error().message);
        }
        pmu_group.emplace(std::move(*opened));
        report.meta.pmu = true;
        report.meta.pmu_reason = "ok";
        break;
    }
    }

    // Order sizes ascending cleanly so emitted results are deterministic by (algorithm, scenario,
    // n).
    std::vector<std::size_t> ordered_sizes(config.sizes.begin(), config.sizes.end());
    order_scalars_asc(std::span<std::size_t>{ordered_sizes});

    // Pre-generate base inputs once per (scenario, n) so every strategy sees the exact same input.
    struct ScenarioInput {
        ScenarioKind scenario;
        std::size_t n;
        std::vector<Game> data;
    };
    std::vector<ScenarioInput> inputs;
    inputs.reserve(config.scenarios.size() * ordered_sizes.size());
    for (const ScenarioKind scenario : config.scenarios) {
        for (const std::size_t n : ordered_sizes) {
            inputs.push_back(ScenarioInput{
                .scenario = scenario,
                .n = n,
                .data = generator.generate(scenario, n, config.seed, config.incremental_k),
            });
        }
    }

    report.results.reserve(strategies.size() * inputs.size());
    PerfCounterGroup* pmu_ptr = pmu_group.has_value() ? &(*pmu_group) : nullptr;

    for (const SortStrategy* strategy : strategies) {
        if (strategy == nullptr) {
            continue;
        }
        for (const auto& item : inputs) {
            report.results.push_back(run_one(*strategy, item.scenario, item.n, item.data,
                                             config.warmup_reps, config.reps, pmu_ptr));
        }
    }

    return report;
}

} // namespace sortbench
