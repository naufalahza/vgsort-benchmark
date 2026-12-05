#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace sortbench {

enum class PmuMode {
    Auto,
    On,
    Off,
};

[[nodiscard]] constexpr std::string_view to_string(PmuMode mode) noexcept {
    switch (mode) {
    case PmuMode::Auto:
        return "auto";
    case PmuMode::On:
        return "on";
    case PmuMode::Off:
        return "off";
    }
    return "unknown";
}

[[nodiscard]] std::expected<PmuMode, std::string> parse_pmu_mode(std::string_view text);

struct PerfSample {
    std::uint64_t cycles = 0;
    std::uint64_t instructions = 0;
    double ipc = 0.0;
    std::uint64_t llc_misses = 0;
    std::uint64_t branch_misses = 0;
};

struct PmuError {
    int err_no = 0;
    std::string message;
};

struct PmuProbeResult {
    bool available = false;
    std::string reason;
};

class PerfCounterGroup {
public:
    PerfCounterGroup() noexcept = default;
    ~PerfCounterGroup() noexcept;

    PerfCounterGroup(const PerfCounterGroup&) = delete;
    PerfCounterGroup& operator=(const PerfCounterGroup&) = delete;

    PerfCounterGroup(PerfCounterGroup&& other) noexcept;
    PerfCounterGroup& operator=(PerfCounterGroup&& other) noexcept;

    [[nodiscard]] static std::expected<PerfCounterGroup, PmuError> open() noexcept;
    [[nodiscard]] static PmuProbeResult probe() noexcept;

    void start() noexcept;
    [[nodiscard]] std::expected<PerfSample, PmuError> stop() noexcept;

    [[nodiscard]] bool is_open() const noexcept { return leader_fd_ >= 0; }

private:
    void close_all() noexcept;

    int leader_fd_ = -1;
    int instr_fd_ = -1;
    int cache_fd_ = -1;
    int branch_fd_ = -1;

    std::uint64_t cycles_id_ = 0;
    std::uint64_t instr_id_ = 0;
    std::uint64_t cache_id_ = 0;
    std::uint64_t branch_id_ = 0;
};

} // namespace sortbench
