#include "sortbench/json_reporter.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <fstream>
#include <string>

namespace sortbench {

nlohmann::json to_json(const PerfSample& sample) {
    return nlohmann::json{
        {"cycles", sample.cycles},
        {"instructions", sample.instructions},
        {"ipc", sample.ipc},
        {"llc_misses", sample.llc_misses},
        {"branch_misses", sample.branch_misses},
    };
}

nlohmann::json to_json(const Game& game) {
    nlohmann::json year_json = nullptr;
    if (game.year.has_value()) {
        year_json = *game.year;
    }

    return nlohmann::json{
        {"rank", game.rank},
        {"name", game.name},
        {"platform", game.platform},
        {"year", year_json},
        {"genre", game.genre},
        {"publisher", game.publisher},
        {"global_sales", game.global_sales},
    };
}

nlohmann::json make_info_json(const EnvInfo& info) {
    nlohmann::json algos = nlohmann::json::array();
    for (const auto& [name, kind] : info.algorithms) {
        algos.push_back(nlohmann::json{{"name", name}, {"kind", kind}});
    }

    return nlohmann::json{
        {"cpu", info.cpu},
        {"compiler", info.compiler},
        {"flags", info.flags},
        {"pmu_available", info.pmu_available},
        {"pmu_reason", info.pmu_reason},
        {"algorithms", std::move(algos)},
    };
}

nlohmann::json make_sort_json(const SortReportMeta& meta, const SingleSortResult& result,
                              std::size_t top_n) {
    nlohmann::json genre_json = nullptr;
    if (meta.genre_filter.has_value() && !meta.genre_filter->empty()) {
        genre_json = *meta.genre_filter;
    }

    nlohmann::json publisher_json = nullptr;
    if (meta.publisher_filter.has_value() && !meta.publisher_filter->empty()) {
        publisher_json = *meta.publisher_filter;
    }

    nlohmann::json pmu_json = nullptr;
    if (result.pmu.has_value()) {
        pmu_json = to_json(*result.pmu);
    }

    nlohmann::json top_games = nlohmann::json::array();
    const std::size_t limit = std::min(top_n, result.sorted_data.size());
    for (std::size_t i = 0; i < limit; ++i) {
        top_games.push_back(to_json(result.sorted_data[i]));
    }

    return nlohmann::json{
        {"meta",
         {
             {"algorithm", meta.algorithm},
             {"kind", meta.kind},
             {"scenario", meta.scenario},
             {"n", meta.n},
             {"seed", meta.seed},
             {"genre_filter", genre_json},
             {"publisher_filter", publisher_json},
             {"pmu_enabled", meta.pmu_enabled},
             {"validated_sorted", meta.validated_sorted},
         }},
        {"metrics",
         {
             {"elapsed_ns", result.elapsed_ns},
             {"comparisons", result.ops.comparisons},
             {"moves", result.ops.moves},
             {"allocations", result.ops.allocations},
             {"max_depth", result.ops.max_recursion_depth},
             {"pmu", pmu_json},
         }},
        {"top_games", std::move(top_games)},
    };
}

nlohmann::json make_bench_summary_json(const BenchmarkReport& report) {
    nlohmann::json results_arr = nlohmann::json::array();
    for (const auto& entry : report.results) {
        nlohmann::json pmu_json = nullptr;
        if (entry.pmu.has_value()) {
            pmu_json = to_json(*entry.pmu);
        }

        results_arr.push_back(nlohmann::json{
            {"algorithm", entry.algorithm},
            {"kind", entry.kind},
            {"scenario", entry.scenario},
            {"n", entry.n},
            {"time_ns",
             {
                 {"median", entry.time_ns.median},
                 {"p25", entry.time_ns.p25},
                 {"p75", entry.time_ns.p75},
             }},
            {"comparisons", entry.ops.comparisons},
            {"moves", entry.ops.moves},
            {"allocations", entry.ops.allocations},
            {"max_depth", entry.ops.max_recursion_depth},
            {"pmu", pmu_json},
        });
    }

    return nlohmann::json{
        {"meta",
         {
             {"cpu", report.meta.cpu},
             {"compiler", report.meta.compiler},
             {"flags", report.meta.flags},
             {"pmu", report.meta.pmu},
             {"pmu_reason", report.meta.pmu_reason},
             {"reps", report.meta.reps},
             {"seed", report.meta.seed},
         }},
        {"results", std::move(results_arr)},
    };
}

std::string make_bench_raw_csv(const BenchmarkReport& report) {
    std::string out =
        "algorithm,kind,scenario,n,rep,elapsed_ns,comparisons,moves,allocations,max_depth,"
        "cycles,instructions,ipc,llc_misses,branch_misses\n";

    for (const auto& entry : report.results) {
        for (const auto& raw : entry.raw_samples) {
            out += std::format("{},{},{},{},{},{},{},{},{},{},", raw.algorithm, raw.kind,
                               raw.scenario, raw.n, raw.rep, raw.elapsed_ns, raw.ops.comparisons,
                               raw.ops.moves, raw.ops.allocations, raw.ops.max_recursion_depth);
            if (raw.pmu.has_value()) {
                out += std::format("{},{},{:.6f},{},{}\n", raw.pmu->cycles, raw.pmu->instructions,
                                   raw.pmu->ipc, raw.pmu->llc_misses, raw.pmu->branch_misses);
            } else {
                out += ",,,,\n";
            }
        }
    }

    return out;
}

std::expected<void, std::string> write_bench_outputs(const BenchmarkReport& report,
                                                     const std::filesystem::path& out_dir) {
    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);
    if (ec) {
        return std::unexpected("Failed to create output directory '" + out_dir.string() +
                               "': " + ec.message());
    }

    const auto summary_path = out_dir / "bench_summary.json";
    {
        std::ofstream f(summary_path, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) {
            return std::unexpected("Failed to open '" + summary_path.string() + "' for writing");
        }
        const std::string payload = make_bench_summary_json(report).dump(2) + "\n";
        f.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        if (!f.good()) {
            return std::unexpected("Failed writing '" + summary_path.string() + "'");
        }
    }

    const auto raw_path = out_dir / "bench_raw.csv";
    {
        std::ofstream f(raw_path, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) {
            return std::unexpected("Failed to open '" + raw_path.string() + "' for writing");
        }
        const std::string csv = make_bench_raw_csv(report);
        f.write(csv.data(), static_cast<std::streamsize>(csv.size()));
        if (!f.good()) {
            return std::unexpected("Failed writing '" + raw_path.string() + "'");
        }
    }

    return {};
}

} // namespace sortbench
