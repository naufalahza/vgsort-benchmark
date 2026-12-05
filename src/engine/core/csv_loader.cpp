#include "sortbench/csv_loader.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sortbench {

namespace {

constexpr std::size_t kExpectedColumns = 11;

[[nodiscard]] std::string_view trim_ascii(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r')) {
        sv.remove_suffix(1);
    }
    return sv;
}

[[nodiscard]] std::optional<int> parse_int_strict(std::string_view raw) noexcept {
    const std::string_view sv = trim_ascii(raw);
    if (sv.empty()) {
        return std::nullopt;
    }
    int value = 0;
    const auto* begin = sv.data();
    const auto* end = sv.data() + sv.size();
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] std::optional<double> parse_double_strict(std::string_view raw) noexcept {
    const std::string_view sv = trim_ascii(raw);
    if (sv.empty()) {
        return std::nullopt;
    }
    double value = 0.0;
    const auto* begin = sv.data();
    const auto* end = sv.data() + sv.size();
    const auto [ptr, ec] = std::from_chars(begin, end, value);
    if (ec != std::errc{} || ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

struct ParsedRow {
    std::vector<std::string> fields;
    std::size_t line_number = 0;
    bool malformed_quotes = false;
};

// Parse one RFC 4180 line (supporting commas inside double quotes and "" escapes).
// Parsing per physical line isolates any unclosed-quote corruption to a single row.
[[nodiscard]] ParsedRow parse_csv_line(std::string_view line, std::size_t line_number) {
    ParsedRow row;
    row.line_number = line_number;
    row.fields.reserve(kExpectedColumns);

    std::size_t pos = 0;
    const std::size_t len = line.size();

    while (true) {
        std::string field;
        if (pos < len && line[pos] == '"') {
            ++pos; // consume opening quote
            bool closed = false;
            while (pos < len) {
                const char ch = line[pos++];
                if (ch == '"') {
                    if (pos < len && line[pos] == '"') {
                        field.push_back('"');
                        ++pos;
                    } else {
                        closed = true;
                        break;
                    }
                } else {
                    field.push_back(ch);
                }
            }
            if (!closed) {
                row.malformed_quotes = true;
            }
            if (pos < len) {
                if (line[pos] == ',') {
                    ++pos;
                    row.fields.push_back(std::move(field));
                    continue;
                }
                // Unexpected trailing characters after closing quote before delimiter.
                row.malformed_quotes = true;
                while (pos < len && line[pos] != ',') {
                    field.push_back(line[pos++]);
                }
                row.fields.push_back(std::move(field));
                if (pos < len && line[pos] == ',') {
                    ++pos;
                    continue;
                }
                break;
            }
            row.fields.push_back(std::move(field));
            break;
        }

        while (pos < len && line[pos] != ',') {
            field.push_back(line[pos++]);
        }
        row.fields.push_back(std::move(field));
        if (pos < len && line[pos] == ',') {
            ++pos;
            continue;
        }
        break;
    }

    return row;
}

[[nodiscard]] std::vector<ParsedRow> parse_rfc4180_rows(std::string_view content) {
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        content.remove_prefix(3);
    }

    std::vector<ParsedRow> rows;
    std::size_t pos = 0;
    std::size_t line_number = 0;
    const std::size_t len = content.size();

    while (pos < len) {
        ++line_number;
        const std::size_t line_start = pos;
        while (pos < len && content[pos] != '\n' && content[pos] != '\r') {
            ++pos;
        }
        const std::string_view line = content.substr(line_start, pos - line_start);

        if (pos < len && content[pos] == '\r') {
            ++pos;
            if (pos < len && content[pos] == '\n') {
                ++pos;
            }
        } else if (pos < len && content[pos] == '\n') {
            ++pos;
        }

        if (line.empty()) {
            continue;
        }
        rows.push_back(parse_csv_line(line, line_number));
    }

    return rows;
}

} // namespace

std::expected<CsvLoadResult, CsvError> parse_games_csv(std::string_view content) {
    auto rows = parse_rfc4180_rows(content);
    if (rows.empty()) {
        return std::unexpected(CsvError{"CSV content is empty"});
    }

    const auto& header = rows.front();
    if (header.fields.size() != kExpectedColumns || trim_ascii(header.fields[0]) != "Rank" ||
        trim_ascii(header.fields[10]) != "Global_Sales") {
        return std::unexpected(
            CsvError{"Invalid CSV header: expected 11 columns starting with Rank and ending with "
                     "Global_Sales"});
    }

    CsvLoadResult result;
    result.games.reserve(rows.size() - 1);

    for (std::size_t i = 1; i < rows.size(); ++i) {
        auto& row = rows[i];

        if (row.malformed_quotes) {
            ++result.skipped_rows;
            result.warnings.push_back("Line " + std::to_string(row.line_number) +
                                      ": malformed quoted field");
            continue;
        }

        if (row.fields.size() != kExpectedColumns) {
            ++result.skipped_rows;
            result.warnings.push_back("Line " + std::to_string(row.line_number) + ": expected " +
                                      std::to_string(kExpectedColumns) + " columns, got " +
                                      std::to_string(row.fields.size()));
            continue;
        }

        const auto rank = parse_int_strict(row.fields[0]);
        if (!rank.has_value()) {
            ++result.skipped_rows;
            result.warnings.push_back("Line " + std::to_string(row.line_number) +
                                      ": invalid Rank '" + row.fields[0] + "'");
            continue;
        }

        std::optional<int> year;
        const std::string_view year_sv = trim_ascii(row.fields[3]);
        if (!year_sv.empty() && year_sv != "N/A") {
            const auto parsed_year = parse_int_strict(year_sv);
            if (!parsed_year.has_value()) {
                ++result.skipped_rows;
                result.warnings.push_back("Line " + std::to_string(row.line_number) +
                                          ": invalid Year '" + row.fields[3] + "'");
                continue;
            }
            year = *parsed_year;
        }

        const auto global_sales = parse_double_strict(row.fields[10]);
        if (!global_sales.has_value() || *global_sales < 0.0) {
            ++result.skipped_rows;
            result.warnings.push_back("Line " + std::to_string(row.line_number) +
                                      ": invalid Global_Sales '" + row.fields[10] + "'");
            continue;
        }

        std::string publisher = std::move(row.fields[5]);
        if (trim_ascii(publisher).empty()) {
            publisher = "N/A";
        }

        Game game;
        game.rank = *rank;
        game.name = std::move(row.fields[1]);
        game.platform = std::move(row.fields[2]);
        game.year = year;
        game.genre = std::move(row.fields[4]);
        game.publisher = std::move(publisher);
        game.global_sales = *global_sales;

        result.games.push_back(std::move(game));
    }

    return result;
}

std::expected<CsvLoadResult, CsvError> load_games_csv(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::unexpected(CsvError{"Failed to open CSV file: " + path.string()});
    }

    file.seekg(0, std::ios::end);
    const auto end_pos = file.tellg();
    if (end_pos < 0) {
        return std::unexpected(CsvError{"Failed to determine size of CSV file: " + path.string()});
    }

    std::string buffer(static_cast<std::size_t>(end_pos), '\0');
    file.seekg(0, std::ios::beg);
    if (!buffer.empty() && !file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()))) {
        return std::unexpected(CsvError{"Failed to read CSV file: " + path.string()});
    }

    return parse_games_csv(buffer);
}

} // namespace sortbench
