#pragma once

#include <optional>
#include <string>

namespace sortbench {

struct Game {
    int rank = 0;
    std::string name;
    std::string platform;
    std::optional<int> year;
    std::string genre;
    std::string publisher;
    double global_sales = 0.0;

    [[nodiscard]] bool operator==(const Game&) const = default;
};

} // namespace sortbench
