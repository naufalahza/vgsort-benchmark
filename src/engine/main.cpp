#include "sortbench/benchmark.hpp"
#include "sortbench/csv_loader.hpp"
#include "sortbench/json_reporter.hpp"
#include "sortbench/perf_counters.hpp"
#include "sortbench/scenario.hpp"
#include "sortbench/strategy_registry.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <optional>
#if __has_include(<print>)
#include <print>
#endif
#if !defined(__cpp_lib_print) || __cpp_lib_print < 202207L
#include <format>
#endif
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
#endif

namespace {

#if defined(__cpp_lib_print) && __cpp_lib_print >= 202207L
template <typename... Args> void println_out(std::format_string<Args...> fmt, Args&&... args) {
    std::println(fmt, std::forward<Args>(args)...);
}

template <typename... Args> void println_err(std::format_string<Args...> fmt, Args&&... args) {
    std::println(stderr, fmt, std::forward<Args>(args)...);
}
#else
template <typename... Args> void println_out(std::format_string<Args...> fmt, Args&&... args) {
    const std::string line = std::format(fmt, std::forward<Args>(args)...);
    std::fwrite(line.data(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
}

template <typename... Args> void println_err(std::format_string<Args...> fmt, Args&&... args) {
    const std::string line = std::format(fmt, std::forward<Args>(args)...);
    std::fwrite(line.data(), 1, line.size(), stderr);
    std::fputc('\n', stderr);
}
#endif

[[nodiscard]] std::vector<std::string_view> split_csv_tokens(std::string_view input) {
    std::vector<std::string_view> tokens;
    std::size_t start = 0;
    while (start <= input.size()) {
        const std::size_t comma = input.find(',', start);
        std::string_view part = comma == std::string_view::npos
                                    ? input.substr(start)
                                    : input.substr(start, comma - start);
        while (!part.empty() && (part.front() == ' ' || part.front() == '\t')) {
            part.remove_prefix(1);
        }
        while (!part.empty() && (part.back() == ' ' || part.back() == '\t')) {
            part.remove_suffix(1);
        }
        if (!part.empty()) {
            tokens.push_back(part);
        }
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }
    return tokens;
}

[[nodiscard]] std::expected<std::vector<std::size_t>, std::string>
parse_sizes_list(std::string_view text) {
    const auto tokens = split_csv_tokens(text);
    if (tokens.empty()) {
        return std::unexpected("At least one size must be specified in --sizes");
    }
    std::vector<std::size_t> sizes;
    sizes.reserve(tokens.size());
    for (const auto tok : tokens) {
        std::size_t val = 0;
        const auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), val);
        if (ec != std::errc{} || ptr != tok.data() + tok.size() || val == 0) {
            return std::unexpected("Invalid size in --sizes: '" + std::string{tok} + "'");
        }
        sizes.push_back(val);
    }
    return sizes;
}

[[nodiscard]] std::expected<std::vector<sortbench::ScenarioKind>, std::string>
parse_scenarios_list(std::string_view text) {
    const auto tokens = split_csv_tokens(text);
    if (tokens.empty()) {
        return std::unexpected("At least one scenario must be specified in --scenarios");
    }
    std::vector<sortbench::ScenarioKind> scenarios;
    scenarios.reserve(tokens.size());
    for (const auto tok : tokens) {
        auto parsed = sortbench::parse_scenario_kind(tok);
        if (!parsed.has_value()) {
            return std::unexpected(parsed.error());
        }
        scenarios.push_back(*parsed);
    }
    return scenarios;
}

int handle_info(const sortbench::StrategyRegistry& registry, bool as_json) {
    const auto probe = sortbench::PerfCounterGroup::probe();
    sortbench::EnvInfo info;
    info.cpu = sortbench::detect_cpu_model();
    info.compiler = sortbench::detect_compiler_info();
    info.flags = sortbench::detect_build_flags();
    info.pmu_available = probe.available;
    info.pmu_reason = probe.reason;
    for (const sortbench::SortStrategy* strategy : registry.all()) {
        info.algorithms.emplace_back(std::string{strategy->name()},
                                     std::string{sortbench::to_string(strategy->kind())});
    }

    if (as_json) {
        println_out("{}", sortbench::make_info_json(info).dump(2));
        return 0;
    }

    println_out("sortbench 1.0.0 — Environment Info");
    println_out("  CPU       : {}", info.cpu);
    println_out("  Compiler  : {}", info.compiler);
    println_out("  Flags     : {}", info.flags);
    println_out("  PMU       : {} ({})", info.pmu_available ? "available" : "unavailable",
                info.pmu_reason);
    println_out("  Algorithms:");
    for (const auto& [name, kind] : info.algorithms) {
        println_out("    - {} ({})", name, kind);
    }
    return 0;
}

struct SortCliOptions {
    std::filesystem::path data_path = "data/vgsales.csv";
    std::string algo = "merge";
    std::size_t n = 500;
    std::string scenario = "average";
    std::string genre;
    std::string publisher;
    std::uint64_t seed = 42;
    std::size_t top = 50;
    std::size_t incremental_k = 5;
    std::string pmu = "auto";
    bool as_json = false;
};

int handle_sort(const sortbench::StrategyRegistry& registry, const SortCliOptions& opts) {
    const auto strategy_res = registry.get(opts.algo);
    if (!strategy_res.has_value()) {
        println_err("Error: {}", strategy_res.error().message);
        return 1;
    }
    const sortbench::SortStrategy* strategy = *strategy_res;

    const auto scenario_res = sortbench::parse_scenario_kind(opts.scenario);
    if (!scenario_res.has_value()) {
        println_err("Error: {}", scenario_res.error());
        return 1;
    }

    const auto pmu_mode_res = sortbench::parse_pmu_mode(opts.pmu);
    if (!pmu_mode_res.has_value()) {
        println_err("Error: {}", pmu_mode_res.error());
        return 1;
    }

    const auto loaded = sortbench::load_games_csv(opts.data_path);
    if (!loaded.has_value()) {
        println_err("Error: {}", loaded.error().message);
        return 1;
    }
    if (loaded->skipped_rows > 0) {
        println_err("Warning: skipped {} malformed CSV row(s) from '{}'", loaded->skipped_rows,
                    opts.data_path.string());
    }

    sortbench::FilterOptions filter;
    if (!opts.genre.empty()) {
        filter.genre = opts.genre;
    }
    if (!opts.publisher.empty()) {
        filter.publisher = opts.publisher;
    }

    const auto filtered = sortbench::filter_games(loaded->games, filter);
    if (filtered.empty()) {
        println_err("Error: no games matched the specified filters");
        return 1;
    }

    const std::size_t effective_n = opts.n == 0 ? filtered.size() : opts.n;
    sortbench::ScenarioGenerator generator(filtered);
    auto input = generator.generate(*scenario_res, effective_n, opts.seed, opts.incremental_k);

    std::optional<sortbench::PerfCounterGroup> pmu_group;
    bool pmu_enabled = false;
    switch (*pmu_mode_res) {
    case sortbench::PmuMode::Off:
        break;
    case sortbench::PmuMode::Auto: {
        auto opened = sortbench::PerfCounterGroup::open();
        if (opened.has_value()) {
            pmu_group.emplace(std::move(*opened));
            pmu_enabled = true;
        } else {
            println_err("Notice: PMU unavailable ({}); continuing with timer+OpCounter",
                        opened.error().message);
        }
        break;
    }
    case sortbench::PmuMode::On: {
        auto opened = sortbench::PerfCounterGroup::open();
        if (!opened.has_value()) {
            println_err("Error: PMU required (--pmu on) but unavailable: {}",
                        opened.error().message);
            return 1;
        }
        pmu_group.emplace(std::move(*opened));
        pmu_enabled = true;
        break;
    }
    }

    sortbench::PerfCounterGroup* pmu_ptr = pmu_group.has_value() ? &(*pmu_group) : nullptr;
    const auto result = sortbench::measure_single_sort(*strategy, std::move(input), pmu_ptr);

    sortbench::SortReportMeta meta;
    meta.algorithm = std::string{strategy->name()};
    meta.kind = std::string{sortbench::to_string(strategy->kind())};
    meta.scenario = std::string{sortbench::to_string(*scenario_res)};
    meta.n = result.sorted_data.size();
    meta.seed = opts.seed;
    meta.genre_filter = filter.genre;
    meta.publisher_filter = filter.publisher;
    meta.pmu_enabled = pmu_enabled && result.pmu.has_value();
    meta.validated_sorted = result.validated_sorted;

    if (opts.as_json) {
        println_out("{}", sortbench::make_sort_json(meta, result, opts.top).dump(2));
        return result.validated_sorted ? 0 : 2;
    }

    println_out("Algorithm : {} ({})", meta.algorithm, meta.kind);
    println_out("Scenario  : {} | n={} | seed={} | validated={}", meta.scenario, meta.n, meta.seed,
                meta.validated_sorted ? "true" : "false");
    println_out("Metrics   : elapsed_ns={} | comparisons={} | moves={}", result.elapsed_ns,
                result.ops.comparisons, result.ops.moves);
    if (result.pmu.has_value()) {
        println_out("PMU       : cycles={} | instructions={} | ipc={:.3f} | llc_misses={} | "
                    "branch_misses={}",
                    result.pmu->cycles, result.pmu->instructions, result.pmu->ipc,
                    result.pmu->llc_misses, result.pmu->branch_misses);
    }

    const std::size_t show = std::min(opts.top, result.sorted_data.size());
    println_out("Top {} games:", show);
    for (std::size_t i = 0; i < show; ++i) {
        const auto& g = result.sorted_data[i];
        println_out("  {:>3}. {:<40} | {:<6} | {:<12} | {:.2f}M", i + 1, g.name, g.platform,
                    g.genre, g.global_sales);
    }
    return result.validated_sorted ? 0 : 2;
}

struct BenchCliOptions {
    std::filesystem::path data_path = "data/vgsales.csv";
    std::string sizes = "100,200,400,600,800,1000";
    std::string scenarios = "best,average,worst";
    std::string algos;
    std::size_t reps = 31;
    std::size_t warmup = 3;
    std::uint64_t seed = 42;
    std::size_t incremental_k = 5;
    std::string pmu = "auto";
    std::filesystem::path out_dir = "results";
    bool as_json = false;
};

int handle_bench(const sortbench::StrategyRegistry& registry, const BenchCliOptions& opts) {
    const auto sizes_res = parse_sizes_list(opts.sizes);
    if (!sizes_res.has_value()) {
        println_err("Error: {}", sizes_res.error());
        return 1;
    }

    const auto scenarios_res = parse_scenarios_list(opts.scenarios);
    if (!scenarios_res.has_value()) {
        println_err("Error: {}", scenarios_res.error());
        return 1;
    }

    const auto pmu_mode_res = sortbench::parse_pmu_mode(opts.pmu);
    if (!pmu_mode_res.has_value()) {
        println_err("Error: {}", pmu_mode_res.error());
        return 1;
    }

    std::vector<const sortbench::SortStrategy*> strategies;
    if (opts.algos.empty()) {
        strategies = registry.all();
    } else {
        for (const auto tok : split_csv_tokens(opts.algos)) {
            const auto res = registry.get(tok);
            if (!res.has_value()) {
                println_err("Error: {}", res.error().message);
                return 1;
            }
            strategies.push_back(*res);
        }
    }

    const auto loaded = sortbench::load_games_csv(opts.data_path);
    if (!loaded.has_value()) {
        println_err("Error: {}", loaded.error().message);
        return 1;
    }
    if (loaded->skipped_rows > 0) {
        println_err("Warning: skipped {} malformed CSV row(s) from '{}'", loaded->skipped_rows,
                    opts.data_path.string());
    }

    sortbench::ScenarioGenerator generator(loaded->games);
    sortbench::BenchmarkConfig cfg;
    cfg.scenarios = *scenarios_res;
    cfg.sizes = *sizes_res;
    cfg.reps = opts.reps;
    cfg.warmup_reps = opts.warmup;
    cfg.seed = opts.seed;
    cfg.incremental_k = opts.incremental_k;
    cfg.pmu_mode = *pmu_mode_res;

    sortbench::BenchmarkHarness harness;
    const auto report_res = harness.run(strategies, generator, cfg);
    if (!report_res.has_value()) {
        println_err("Error: {}", report_res.error());
        return 1;
    }

    for (const auto& warning : report_res->warnings) {
        println_err("Notice: {}", warning);
    }

    const auto write_res = sortbench::write_bench_outputs(*report_res, opts.out_dir);
    if (!write_res.has_value()) {
        println_err("Error: {}", write_res.error());
        return 1;
    }

    if (opts.as_json) {
        println_out("{}", sortbench::make_bench_summary_json(*report_res).dump(2));
        return 0;
    }

    println_out("Benchmark complete ({} configurations, reps={}, pmu={}).",
                report_res->results.size(), report_res->meta.reps,
                report_res->meta.pmu ? "true" : "false");
    println_out("  Summary : {}", (opts.out_dir / "bench_summary.json").string());
    println_out("  Raw CSV : {}", (opts.out_dir / "bench_raw.csv").string());
    return 0;
}

} // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
#endif
    const auto registry = sortbench::StrategyRegistry::create_default();

    CLI::App app{"Analisis Algoritma Pengurutan Insertion dan Merge pada Penjualan Global Video Game (Engine C++23)"};
    app.set_version_flag("-v,--version", "1.0.0");
    app.require_subcommand(1);

    // Subcommand: info
    bool info_json = false;
    auto* cmd_info =
        app.add_subcommand("info", "Show CPU, compiler, PMU availability, and algorithms");
    cmd_info->add_flag("--json", info_json, "Emit machine-readable JSON to stdout");

    // Subcommand: sort
    SortCliOptions sort_opts;
    auto* cmd_sort = app.add_subcommand("sort", "Sort video games descending by Global_Sales");
    cmd_sort->add_option("--data", sort_opts.data_path, "Path to vgsales.csv")
        ->default_val("data/vgsales.csv");
    cmd_sort->add_option("--algo", sort_opts.algo, "Algorithm strategy (insertion|merge)")
        ->default_val("merge");
    cmd_sort->add_option("--n", sort_opts.n, "Number of games to sort (0 = all filtered)")
        ->default_val(500);
    cmd_sort
        ->add_option("--scenario", sort_opts.scenario,
                     "Scenario (best|average|worst|incremental|random|nearly_sorted|reversed)")
        ->default_val("average");
    cmd_sort->add_option("--genre", sort_opts.genre, "Optional Genre filter");
    cmd_sort->add_option("--publisher", sort_opts.publisher, "Optional Publisher filter");
    cmd_sort->add_option("--seed", sort_opts.seed, "Deterministic RNG seed")->default_val(42);
    cmd_sort->add_option("--top", sort_opts.top, "Number of top sorted games to return")
        ->default_val(50);
    cmd_sort
        ->add_option("--incremental-k", sort_opts.incremental_k,
                     "Number of newly appended items for incremental scenario")
        ->default_val(5);
    cmd_sort->add_option("--pmu", sort_opts.pmu, "PMU mode (auto|on|off)")->default_val("auto");
    cmd_sort->add_flag("--json", sort_opts.as_json, "Emit machine-readable JSON to stdout");

    // Subcommand: bench
    BenchCliOptions bench_opts;
    auto* cmd_bench = app.add_subcommand("bench", "Run controlled multi-size sorting benchmark");
    cmd_bench->add_option("--data", bench_opts.data_path, "Path to vgsales.csv")
        ->default_val("data/vgsales.csv");
    cmd_bench->add_option("--sizes", bench_opts.sizes, "Comma-separated input sizes")
        ->default_val("100,200,400,600,800,1000");
    cmd_bench->add_option("--scenarios", bench_opts.scenarios, "Comma-separated scenarios")
        ->default_val("best,average,worst");
    cmd_bench->add_option("--algos", bench_opts.algos,
                          "Optional comma-separated algorithms (default: all registered)");
    cmd_bench->add_option("--reps", bench_opts.reps, "Measured repetitions per point")
        ->default_val(31);
    cmd_bench->add_option("--warmup", bench_opts.warmup, "Warm-up repetitions per point")
        ->default_val(3);
    cmd_bench->add_option("--seed", bench_opts.seed, "Deterministic RNG seed")->default_val(42);
    cmd_bench
        ->add_option("--incremental-k", bench_opts.incremental_k,
                     "Number of newly appended items for incremental scenario")
        ->default_val(5);
    cmd_bench->add_option("--pmu", bench_opts.pmu, "PMU mode (auto|on|off)")->default_val("auto");
    cmd_bench->add_option("--out", bench_opts.out_dir, "Output directory for JSON and CSV")
        ->default_val("results");
    cmd_bench->add_flag("--json", bench_opts.as_json, "Also print bench_summary JSON to stdout");

    CLI11_PARSE(app, argc, argv);

    if (cmd_info->parsed()) {
        return handle_info(registry, info_json);
    }
    if (cmd_sort->parsed()) {
        return handle_sort(registry, sort_opts);
    }
    if (cmd_bench->parsed()) {
        return handle_bench(registry, bench_opts);
    }

    return 0;
}
