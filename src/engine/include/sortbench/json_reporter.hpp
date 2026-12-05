#pragma once

#include "sortbench/benchmark.hpp"
#include "sortbench/game.hpp"
#include "sortbench/perf_counters.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sortbench {

struct EnvInfo {
    std::string cpu;
    std::string compiler;
    std::string flags;
    bool pmu_available = false;
    std::string pmu_reason;
    std::vector<std::pair<std::string, std::string>> algorithms;
};

struct SortReportMeta {
    std::string algorithm;
    std::string kind;
    std::string scenario;
    std::size_t n = 0;
    std::uint64_t seed = 42;
    std::optional<std::string> genre_filter;
    std::optional<std::string> publisher_filter;
    bool pmu_enabled = false;
    bool validated_sorted = false;
};

[[nodiscard]] nlohmann::json to_json(const PerfSample& sample);
[[nodiscard]] nlohmann::json to_json(const Game& game);
[[nodiscard]] nlohmann::json make_info_json(const EnvInfo& info);
[[nodiscard]] nlohmann::json make_sort_json(const SortReportMeta& meta,
                                            const SingleSortResult& result, std::size_t top_n);
[[nodiscard]] nlohmann::json make_bench_summary_json(const BenchmarkReport& report);
[[nodiscard]] std::string make_bench_raw_csv(const BenchmarkReport& report);

[[nodiscard]] std::expected<void, std::string>
write_bench_outputs(const BenchmarkReport& report, const std::filesystem::path& out_dir);

} // namespace sortbench
