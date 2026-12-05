#pragma once

#include "sortbench/insertion_sort.hpp"
#include "sortbench/merge_sort.hpp"
#include "sortbench/sort_strategy.hpp"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__cpp_lib_flat_map) && __cpp_lib_flat_map >= 202207L
#include <flat_map>
#else
#include <map>
#endif

namespace sortbench {

struct RegistryError {
    std::string message;
};

class StrategyRegistry {
public:
#if defined(__cpp_lib_flat_map) && __cpp_lib_flat_map >= 202207L
    using MapType = std::flat_map<std::string, std::unique_ptr<SortStrategy>, std::less<>>;
#else
    using MapType = std::map<std::string, std::unique_ptr<SortStrategy>, std::less<>>;
#endif

    StrategyRegistry() = default;

    [[nodiscard]] static StrategyRegistry create_default() {
        StrategyRegistry registry;
        registry.register_strategy(std::make_unique<InsertionSort>());
        registry.register_strategy(std::make_unique<MergeSort>());
        return registry;
    }

    void register_strategy(std::unique_ptr<SortStrategy> strategy) {
        if (!strategy) {
            return;
        }
        std::string key{strategy->name()};
        items_.insert_or_assign(std::move(key), std::move(strategy));
    }

    [[nodiscard]] std::expected<const SortStrategy*, RegistryError>
    get(std::string_view name) const {
        if (const auto it = items_.find(name); it != items_.end()) {
            return it->second.get();
        }
        return std::unexpected(
            RegistryError{"Unknown sorting algorithm: '" + std::string{name} + "'"});
    }

    [[nodiscard]] std::vector<std::string_view> list() const {
        std::vector<std::string_view> names;
        names.reserve(items_.size());
        for (const auto& [key, _] : items_) {
            names.push_back(key);
        }
        return names;
    }

    [[nodiscard]] std::vector<const SortStrategy*> all() const {
        std::vector<const SortStrategy*> strategies;
        strategies.reserve(items_.size());
        for (const auto& [_, strategy] : items_) {
            strategies.push_back(strategy.get());
        }
        return strategies;
    }

    [[nodiscard]] std::size_t size() const noexcept { return items_.size(); }

    template <typename Self> [[nodiscard]] auto&& items(this Self&& self) noexcept {
        return std::forward<Self>(self).items_;
    }

private:
    MapType items_;
};

} // namespace sortbench
