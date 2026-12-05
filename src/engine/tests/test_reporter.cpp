#include "sortbench/benchmark.hpp"
#include "sortbench/json_reporter.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace sortbench {
namespace {

TEST(JsonReporterTest, InfoJsonMatchesContractSchema) {
    EnvInfo info{
        .cpu = "AMD Ryzen 5 6600H",
        .compiler = "g++ 15.2.0",
        .flags = "-O2 -march=native -fno-omit-frame-pointer",
        .pmu_available = false,
        .pmu_reason = "perf_event_paranoid=2",
        .algorithms = {{"insertion", "iterative"}, {"merge", "recursive"}},
    };

    const auto j = make_info_json(info);
    EXPECT_EQ(j.at("cpu"), "AMD Ryzen 5 6600H");
    EXPECT_EQ(j.at("compiler"), "g++ 15.2.0");
    EXPECT_EQ(j.at("flags"), "-O2 -march=native -fno-omit-frame-pointer");
    EXPECT_EQ(j.at("pmu_available"), false);
    EXPECT_EQ(j.at("pmu_reason"), "perf_event_paranoid=2");
    ASSERT_EQ(j.at("algorithms").size(), 2U);
    EXPECT_EQ(j.at("algorithms")[0].at("name"), "insertion");
    EXPECT_EQ(j.at("algorithms")[0].at("kind"), "iterative");
    EXPECT_EQ(j.at("algorithms")[1].at("name"), "merge");
    EXPECT_EQ(j.at("algorithms")[1].at("kind"), "recursive");
}

TEST(JsonReporterTest, SortJsonMatchesContractSchemaWithAndWithoutPmu) {
    SingleSortResult res;
    res.elapsed_ns = 123456;
    res.ops =
        OpCounter{.comparisons = 4210, .moves = 8900, .allocations = 1, .max_recursion_depth = 10};
    res.validated_sorted = true;
    res.sorted_data = {
        Game{.rank = 1,
             .name = "Wii Sports",
             .platform = "Wii",
             .year = 2006,
             .genre = "Sports",
             .publisher = "Nintendo",
             .global_sales = 82.74},
        Game{.rank = 471,
             .name = "Game Without Year",
             .platform = "PS2",
             .year = std::nullopt,
             .genre = "Fighting",
             .publisher = "N/A",
             .global_sales = 3.0},
    };

    SortReportMeta meta{
        .algorithm = "merge",
        .kind = "recursive",
        .scenario = "average",
        .n = 2,
        .seed = 42,
        .genre_filter = std::nullopt,
        .publisher_filter = std::string{"Nintendo"},
        .pmu_enabled = false,
        .validated_sorted = true,
    };

    const auto j = make_sort_json(meta, res, 50);
    EXPECT_EQ(j.at("meta").at("algorithm"), "merge");
    EXPECT_EQ(j.at("meta").at("kind"), "recursive");
    EXPECT_EQ(j.at("meta").at("scenario"), "average");
    EXPECT_EQ(j.at("meta").at("n"), 2U);
    EXPECT_EQ(j.at("meta").at("seed"), 42U);
    EXPECT_TRUE(j.at("meta").at("genre_filter").is_null());
    EXPECT_EQ(j.at("meta").at("publisher_filter"), "Nintendo");
    EXPECT_EQ(j.at("meta").at("pmu_enabled"), false);
    EXPECT_EQ(j.at("meta").at("validated_sorted"), true);

    EXPECT_EQ(j.at("metrics").at("elapsed_ns"), 123456U);
    EXPECT_EQ(j.at("metrics").at("comparisons"), 4210U);
    EXPECT_EQ(j.at("metrics").at("moves"), 8900U);
    EXPECT_EQ(j.at("metrics").at("allocations"), 1U);
    EXPECT_EQ(j.at("metrics").at("max_depth"), 10U);
    EXPECT_TRUE(j.at("metrics").at("pmu").is_null());

    ASSERT_EQ(j.at("top_games").size(), 2U);
    EXPECT_EQ(j.at("top_games")[0].at("year"), 2006);
    EXPECT_TRUE(j.at("top_games")[1].at("year").is_null());

    // Now verify populated PMU serialization.
    res.pmu = PerfSample{
        .cycles = 1000, .instructions = 2500, .ipc = 2.5, .llc_misses = 12, .branch_misses = 3};
    meta.pmu_enabled = true;
    const auto j_pmu = make_sort_json(meta, res, 1);
    EXPECT_EQ(j_pmu.at("top_games").size(), 1U);
    EXPECT_EQ(j_pmu.at("metrics").at("pmu").at("cycles"), 1000U);
    EXPECT_EQ(j_pmu.at("metrics").at("pmu").at("instructions"), 2500U);
    EXPECT_DOUBLE_EQ(j_pmu.at("metrics").at("pmu").at("ipc"), 2.5);
    EXPECT_EQ(j_pmu.at("metrics").at("pmu").at("llc_misses"), 12U);
    EXPECT_EQ(j_pmu.at("metrics").at("pmu").at("branch_misses"), 3U);
}

TEST(JsonReporterTest, BenchSummaryAndRawCsvWriteExpectedFormat) {
    BenchmarkReport report;
    report.meta = BenchmarkMeta{
        .cpu = "TestCPU",
        .compiler = "g++ 15.2.0",
        .flags = "-O2",
        .pmu = false,
        .pmu_reason = "disabled",
        .reps = 2,
        .seed = 42,
    };

    BenchResult entry;
    entry.algorithm = "insertion";
    entry.kind = "iterative";
    entry.scenario = "worst";
    entry.n = 100;
    entry.time_ns = TimeStats{.median = 5000.0, .p25 = 4800.0, .p75 = 5200.0};
    entry.ops =
        OpCounter{.comparisons = 4950, .moves = 5148, .allocations = 0, .max_recursion_depth = 0};
    entry.raw_samples = {
        RawRepSample{.algorithm = "insertion",
                     .kind = "iterative",
                     .scenario = "worst",
                     .n = 100,
                     .rep = 1,
                     .elapsed_ns = 4800,
                     .ops = entry.ops,
                     .pmu = std::nullopt,
                     .validated_sorted = true},
        RawRepSample{.algorithm = "insertion",
                     .kind = "iterative",
                     .scenario = "worst",
                     .n = 100,
                     .rep = 2,
                     .elapsed_ns = 5200,
                     .ops = entry.ops,
                     .pmu = std::nullopt,
                     .validated_sorted = true},
    };
    report.results.push_back(entry);

    const auto tmp_dir = std::filesystem::temp_directory_path() / "sortbench_test_reporter";
    std::filesystem::remove_all(tmp_dir);

    const auto write_res = write_bench_outputs(report, tmp_dir);
    ASSERT_TRUE(write_res.has_value()) << write_res.error();

    {
        std::ifstream f(tmp_dir / "bench_summary.json");
        ASSERT_TRUE(f.is_open());
        const auto parsed = nlohmann::json::parse(f);
        EXPECT_EQ(parsed.at("meta").at("reps"), 2U);
        EXPECT_EQ(parsed.at("meta").at("pmu"), false);
        ASSERT_EQ(parsed.at("results").size(), 1U);
        EXPECT_EQ(parsed.at("results")[0].at("algorithm"), "insertion");
        EXPECT_DOUBLE_EQ(parsed.at("results")[0].at("time_ns").at("median"), 5000.0);
        EXPECT_TRUE(parsed.at("results")[0].at("pmu").is_null());
    }

    {
        std::ifstream f(tmp_dir / "bench_raw.csv");
        ASSERT_TRUE(f.is_open());
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string csv = ss.str();
        EXPECT_NE(csv.find("algorithm,kind,scenario,n,rep,elapsed_ns,comparisons,moves,allocations,"
                           "max_depth,cycles,instructions,ipc,llc_misses,branch_misses\n"),
                  std::string::npos);
        EXPECT_NE(csv.find("insertion,iterative,worst,100,1,4800,4950,5148,0,0,,,,,\n"),
                  std::string::npos);
    }

    std::filesystem::remove_all(tmp_dir);
}

} // namespace
} // namespace sortbench
