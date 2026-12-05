#pragma once

#include "sortbench/game.hpp"

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace sortbench {

struct CsvError {
    std::string message;
};

struct CsvLoadResult {
    std::vector<Game> games;
    std::size_t skipped_rows = 0;
    std::vector<std::string> warnings;
};

[[nodiscard]] std::expected<CsvLoadResult, CsvError> parse_games_csv(std::string_view content);
[[nodiscard]] std::expected<CsvLoadResult, CsvError>
load_games_csv(const std::filesystem::path& path);

} // namespace sortbench
