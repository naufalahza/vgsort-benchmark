#include "sortbench/csv_loader.hpp"
#include "sortbench/game.hpp"
#include "sortbench/scenario.hpp"
#include "sortbench/validation.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace sortbench {
namespace {

TEST(CsvLoaderTest, ParsesQuotedCommasEscapedQuotesCRLFAndNAFields) {
    constexpr const char* kSampleCsv =
        "\xEF\xBB\xBF"
        "Rank,Name,Platform,Year,Genre,Publisher,NA_Sales,EU_Sales,JP_Sales,Other_Sales,"
        "Global_Sales\r\n"
        "945,\"Hey You, Pikachu!\",N64,1998,Simulation,Nintendo,0.83,0.06,0.93,0.01,1.83\r\n"
        "471,wwe Smackdown vs. Raw 2006,PS2,N/A,Fighting,N/A,1.57,1.02,0,0.41,3\n"
        "1200,\"Game \"\"Special\"\", Deluxe\",PC,,Action,\"Destination Software, Inc\","
        "0.5,0.2,0.1,0.05,0.85\r\n";

    const auto parsed = parse_games_csv(kSampleCsv);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_EQ(parsed->skipped_rows, 0U);
    ASSERT_EQ(parsed->games.size(), 3U);

    EXPECT_EQ(parsed->games[0].rank, 945);
    EXPECT_EQ(parsed->games[0].name, "Hey You, Pikachu!");
    EXPECT_EQ(parsed->games[0].year, 1998);
    EXPECT_EQ(parsed->games[0].publisher, "Nintendo");
    EXPECT_DOUBLE_EQ(parsed->games[0].global_sales, 1.83);

    EXPECT_EQ(parsed->games[1].rank, 471);
    EXPECT_FALSE(parsed->games[1].year.has_value());
    EXPECT_EQ(parsed->games[1].publisher, "N/A");
    EXPECT_DOUBLE_EQ(parsed->games[1].global_sales, 3.0);

    EXPECT_EQ(parsed->games[2].rank, 1200);
    EXPECT_EQ(parsed->games[2].name, "Game \"Special\", Deluxe");
    EXPECT_FALSE(parsed->games[2].year.has_value());
    EXPECT_EQ(parsed->games[2].publisher, "Destination Software, Inc");
    EXPECT_DOUBLE_EQ(parsed->games[2].global_sales, 0.85);
}

TEST(CsvLoaderTest, SkipsCorruptedRowsGracefullyWithoutCrashing) {
    constexpr const char* kCorruptCsv =
        "Rank,Name,Platform,Year,Genre,Publisher,NA_Sales,EU_Sales,JP_Sales,Other_Sales,"
        "Global_Sales\n"
        "1,Valid Game,Wii,2006,Sports,Nintendo,41.49,29.02,3.77,8.46,82.74\n"
        "bad_rank,Broken Rank,PC,2010,Action,EA,1,1,1,1,4.0\n"
        "2,Too Few Columns,PC,2010,Action\n"
        "3,Negative Sales,PC,2010,Action,EA,0,0,0,0,-1.25\n"
        "4,NaN Sales,PC,2010,Action,EA,0,0,0,0,NaN\n"
        "5,Bad Year,PC,not_a_year,Action,EA,0,0,0,0,1.0\n"
        "6,\"Unterminated quote,PC,2010,Action,EA,0,0,0,0,1.0\n"
        "7,Second Valid,DS,N/A,Puzzle,Nintendo,1.0,0.5,0.5,0.1,2.10\n";

    const auto parsed = parse_games_csv(kCorruptCsv);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    ASSERT_EQ(parsed->games.size(), 2U);
    EXPECT_EQ(parsed->skipped_rows, 6U);
    EXPECT_EQ(parsed->warnings.size(), 6U);
    EXPECT_EQ(parsed->games[0].rank, 1);
    EXPECT_EQ(parsed->games[1].rank, 7);
    EXPECT_FALSE(parsed->games[1].year.has_value());
}

TEST(CsvLoaderTest, MissingFileReturnsExpectedError) {
    const auto res = load_games_csv("/nonexistent/path/to/vgsales_missing.csv");
    EXPECT_FALSE(res.has_value());
    EXPECT_FALSE(res.error().message.empty());
}

TEST(CsvLoaderTest, LoadsRealVgsalesDataset) {
    const std::filesystem::path csv_path =
        std::filesystem::path(SORTBENCH_SOURCE_DIR) / "data" / "vgsales.csv";
    ASSERT_TRUE(std::filesystem::exists(csv_path));

    const auto loaded = load_games_csv(csv_path);
    ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
    EXPECT_EQ(loaded->games.size(), 16598U);
    EXPECT_EQ(loaded->skipped_rows, 0U);
    EXPECT_EQ(loaded->games.front().name, "Wii Sports");
    EXPECT_DOUBLE_EQ(loaded->games.front().global_sales, 82.74);

    // Spot check known edge-case rows documented in data/NOTES.md.
    bool found_quoted_pikachu = false;
    bool found_na_year = false;
    bool found_comma_publisher = false;
    for (const auto& g : loaded->games) {
        if (g.rank == 945 && g.name == "Hey You, Pikachu!") {
            found_quoted_pikachu = true;
        }
        if (g.rank == 471 && !g.year.has_value() && g.publisher == "N/A") {
            found_na_year = true;
        }
        if (g.publisher == "Destination Software, Inc") {
            found_comma_publisher = true;
        }
    }
    EXPECT_TRUE(found_quoted_pikachu);
    EXPECT_TRUE(found_na_year);
    EXPECT_TRUE(found_comma_publisher);
}

[[nodiscard]] std::vector<Game> make_synthetic_dataset(std::size_t n) {
    std::vector<Game> ds;
    ds.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        ds.push_back(Game{
            .rank = static_cast<int>(i + 1),
            .name = "Game_" + std::to_string(i + 1),
            .platform = (i % 2 == 0) ? "Wii" : "PS2",
            .year = 2000 + static_cast<int>(i % 20),
            .genre = (i % 3 == 0) ? "Action" : ((i % 3 == 1) ? "Sports" : "Racing"),
            .publisher = (i % 2 == 0) ? "Nintendo" : "Electronic Arts",
            .global_sales = static_cast<double>(n - i) * 0.1,
        });
    }
    return ds;
}

TEST(ScenarioGeneratorTest, SamplingIsDeterministicAndWithoutReplacementWhenNLeqDataset) {
    const auto dataset = make_synthetic_dataset(100);
    ScenarioGenerator gen(dataset);

    const auto s1 = gen.sample(40, 42);
    const auto s2 = gen.sample(40, 42);
    const auto s3 = gen.sample(40, 99);

    ASSERT_EQ(s1.size(), 40U);
    EXPECT_EQ(s1, s2);
    EXPECT_NE(s1, s3);

    std::set<int> unique_ranks;
    for (const auto& g : s1) {
        unique_ranks.insert(g.rank);
    }
    EXPECT_EQ(unique_ranks.size(), 40U);
}

TEST(ScenarioGeneratorTest, BootstrapSamplingHandlesNGreaterThanDatasetSize) {
    const auto dataset = make_synthetic_dataset(5);
    ScenarioGenerator gen(dataset);

    const auto b1 = gen.sample(25, 42);
    const auto b2 = gen.sample(25, 42);

    ASSERT_EQ(b1.size(), 25U);
    EXPECT_EQ(b1, b2);
    for (const auto& g : b1) {
        EXPECT_GE(g.rank, 1);
        EXPECT_LE(g.rank, 5);
    }
}

TEST(ScenarioGeneratorTest, GeneratesBestNearlySortedWorstAndIncrementalScenarios) {
    const auto dataset = make_synthetic_dataset(100);
    ScenarioGenerator gen(dataset);

    const auto best = gen.generate(ScenarioKind::Best, 50, 42);
    ASSERT_EQ(best.size(), 50U);
    EXPECT_TRUE(is_sorted_desc(best));

    const auto nearly = gen.nearly_sorted(50, 5, 42);
    ASSERT_EQ(nearly.size(), 50U);
    EXPECT_TRUE(is_sorted_desc(std::span{nearly}.subspan(0, 45)));

    const auto worst = gen.generate(ScenarioKind::Worst, 50, 42);
    ASSERT_EQ(worst.size(), 50U);
    EXPECT_TRUE(is_sorted_asc(worst));

    const auto inc = gen.generate(ScenarioKind::Incremental, 50, 42, 7);
    ASSERT_EQ(inc.size(), 50U);
    EXPECT_TRUE(is_sorted_desc(std::span{inc}.subspan(0, 43)));
}

TEST(ScenarioGeneratorTest, ParsesScenarioAliasesAndFiltersByGenreAndPublisher) {
    EXPECT_EQ(parse_scenario_kind("best"), ScenarioKind::Best);
    EXPECT_EQ(parse_scenario_kind("nearly_sorted"), ScenarioKind::Best);
    EXPECT_EQ(parse_scenario_kind("average"), ScenarioKind::Average);
    EXPECT_EQ(parse_scenario_kind("random"), ScenarioKind::Average);
    EXPECT_EQ(parse_scenario_kind("worst"), ScenarioKind::Worst);
    EXPECT_EQ(parse_scenario_kind("reversed"), ScenarioKind::Worst);
    EXPECT_EQ(parse_scenario_kind("incremental"), ScenarioKind::Incremental);
    EXPECT_FALSE(parse_scenario_kind("invalid").has_value());

    const auto dataset = make_synthetic_dataset(30);
    const auto filtered =
        filter_games(dataset, FilterOptions{.genre = "action", .publisher = "Nintendo"});
    EXPECT_FALSE(filtered.empty());
    for (const auto& g : filtered) {
        EXPECT_EQ(g.genre, "Action");
        EXPECT_EQ(g.publisher, "Nintendo");
    }
}

} // namespace
} // namespace sortbench
