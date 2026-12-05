#include "sortbench/perf_counters.hpp"

#include <cctype>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace sortbench {

namespace {

[[nodiscard]] bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (const auto [ca, cb] : std::views::zip(a, b)) {
        if (std::tolower(static_cast<unsigned char>(ca)) !=
            std::tolower(static_cast<unsigned char>(cb))) {
            return false;
        }
    }
    return true;
}

#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)

[[nodiscard]] long sys_perf_event_open(perf_event_attr* attr, pid_t pid, int cpu, int group_fd,
                                       unsigned long flags) noexcept {
    return ::syscall(SYS_perf_event_open, attr, pid, cpu, group_fd, flags);
}

[[nodiscard]] std::string read_paranoid_level() {
    std::ifstream f("/proc/sys/kernel/perf_event_paranoid");
    std::string val;
    if (f && (f >> val)) {
        return val;
    }
    return "unknown";
}

[[nodiscard]] std::string format_errno_reason(int err, std::string_view event_name) {
    std::string msg = "perf_event_open(" + std::string{event_name} + ") failed: ";
    msg += std::strerror(err);
    msg += " (errno=" + std::to_string(err) + ")";
    if (err == EACCES || err == EPERM) {
        msg += " [perf_event_paranoid=" + read_paranoid_level() + "]";
    } else if (err == ENOENT || err == EOPNOTSUPP) {
        msg += " [hardware PMU event unavailable in this CPU/VM/WSL environment]";
    }
    return msg;
}

[[nodiscard]] int open_event(std::uint32_t type, std::uint64_t config, int group_fd, bool is_leader,
                             std::uint64_t& out_id, int& out_errno) noexcept {
    perf_event_attr attr{};
    attr.type = type;
    attr.size = sizeof(perf_event_attr);
    attr.config = config;
    attr.disabled = is_leader ? 1 : 0;
    attr.exclude_kernel = 1;
    attr.exclude_hv = 1;
    if (is_leader) {
        attr.read_format = PERF_FORMAT_GROUP | PERF_FORMAT_ID;
    }

    const long fd = sys_perf_event_open(&attr, 0, -1, group_fd, PERF_FLAG_FD_CLOEXEC);
    if (fd < 0) {
        out_errno = errno;
        return -1;
    }

    std::uint64_t id = 0;
    if (::ioctl(static_cast<int>(fd), PERF_EVENT_IOC_ID, &id) < 0) {
        out_errno = errno;
        ::close(static_cast<int>(fd));
        return -1;
    }

    out_id = id;
    out_errno = 0;
    return static_cast<int>(fd);
}

#endif // defined(SORTBENCH_HAS_PMU) && defined(__linux__)

} // namespace

std::expected<PmuMode, std::string> parse_pmu_mode(std::string_view text) {
    if (iequals_ascii(text, "auto")) {
        return PmuMode::Auto;
    }
    if (iequals_ascii(text, "on")) {
        return PmuMode::On;
    }
    if (iequals_ascii(text, "off")) {
        return PmuMode::Off;
    }
    return std::unexpected("Unknown PMU mode: '" + std::string{text} + "' (expected auto|on|off)");
}

PerfCounterGroup::~PerfCounterGroup() noexcept { close_all(); }

PerfCounterGroup::PerfCounterGroup(PerfCounterGroup&& other) noexcept
    : leader_fd_(std::exchange(other.leader_fd_, -1)),
      instr_fd_(std::exchange(other.instr_fd_, -1)), cache_fd_(std::exchange(other.cache_fd_, -1)),
      branch_fd_(std::exchange(other.branch_fd_, -1)),
      cycles_id_(std::exchange(other.cycles_id_, 0)), instr_id_(std::exchange(other.instr_id_, 0)),
      cache_id_(std::exchange(other.cache_id_, 0)), branch_id_(std::exchange(other.branch_id_, 0)) {
}

PerfCounterGroup& PerfCounterGroup::operator=(PerfCounterGroup&& other) noexcept {
    if (this != &other) {
        close_all();
        leader_fd_ = std::exchange(other.leader_fd_, -1);
        instr_fd_ = std::exchange(other.instr_fd_, -1);
        cache_fd_ = std::exchange(other.cache_fd_, -1);
        branch_fd_ = std::exchange(other.branch_fd_, -1);
        cycles_id_ = std::exchange(other.cycles_id_, 0);
        instr_id_ = std::exchange(other.instr_id_, 0);
        cache_id_ = std::exchange(other.cache_id_, 0);
        branch_id_ = std::exchange(other.branch_id_, 0);
    }
    return *this;
}

void PerfCounterGroup::close_all() noexcept {
#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)
    auto close_fd = [](int& fd) noexcept {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    };
    close_fd(branch_fd_);
    close_fd(cache_fd_);
    close_fd(instr_fd_);
    close_fd(leader_fd_);
#else
    leader_fd_ = -1;
    instr_fd_ = -1;
    cache_fd_ = -1;
    branch_fd_ = -1;
#endif
    cycles_id_ = 0;
    instr_id_ = 0;
    cache_id_ = 0;
    branch_id_ = 0;
}

std::expected<PerfCounterGroup, PmuError> PerfCounterGroup::open() noexcept {
#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)
    PerfCounterGroup group;
    int err = 0;

    group.leader_fd_ =
        open_event(PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES, -1, true, group.cycles_id_, err);
    if (group.leader_fd_ < 0) {
        try {
            return std::unexpected(PmuError{err, format_errno_reason(err, "HW_CPU_CYCLES")});
        } catch (...) {
            return std::unexpected(PmuError{err, "perf_event_open(HW_CPU_CYCLES) failed"});
        }
    }

    group.instr_fd_ = open_event(PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS, group.leader_fd_,
                                 false, group.instr_id_, err);
    if (group.instr_fd_ < 0) {
        try {
            return std::unexpected(PmuError{err, format_errno_reason(err, "HW_INSTRUCTIONS")});
        } catch (...) {
            return std::unexpected(PmuError{err, "perf_event_open(HW_INSTRUCTIONS) failed"});
        }
    }

    // Cache misses: try generic HW_CACHE_MISSES, fallback to HW_CACHE LL read miss,
    // or degrade partially if unsupported on this CPU/VM.
    group.cache_fd_ = open_event(PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_MISSES, group.leader_fd_,
                                 false, group.cache_id_, err);
    if (group.cache_fd_ < 0 && (err == ENOENT || err == EOPNOTSUPP)) {
        constexpr std::uint64_t kLlcReadMiss =
            static_cast<std::uint64_t>(PERF_COUNT_HW_CACHE_LL) |
            (static_cast<std::uint64_t>(PERF_COUNT_HW_CACHE_OP_READ) << 8U) |
            (static_cast<std::uint64_t>(PERF_COUNT_HW_CACHE_RESULT_MISS) << 16U);
        group.cache_fd_ = open_event(PERF_TYPE_HW_CACHE, kLlcReadMiss, group.leader_fd_, false,
                                     group.cache_id_, err);
        if (group.cache_fd_ < 0 && err != ENOENT && err != EOPNOTSUPP) {
            try {
                return std::unexpected(PmuError{err, format_errno_reason(err, "LLC_READ_MISS")});
            } catch (...) {
                return std::unexpected(PmuError{err, "perf_event_open(LLC_READ_MISS) failed"});
            }
        }
    } else if (group.cache_fd_ < 0) {
        try {
            return std::unexpected(PmuError{err, format_errno_reason(err, "HW_CACHE_MISSES")});
        } catch (...) {
            return std::unexpected(PmuError{err, "perf_event_open(HW_CACHE_MISSES) failed"});
        }
    }

    // Branch misses: partial degradation if unsupported on this CPU/VM.
    group.branch_fd_ = open_event(PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_MISSES, group.leader_fd_,
                                  false, group.branch_id_, err);
    if (group.branch_fd_ < 0 && err != ENOENT && err != EOPNOTSUPP) {
        try {
            return std::unexpected(PmuError{err, format_errno_reason(err, "HW_BRANCH_MISSES")});
        } catch (...) {
            return std::unexpected(PmuError{err, "perf_event_open(HW_BRANCH_MISSES) failed"});
        }
    }

    return group;
#else
    try {
        return std::unexpected(PmuError{ENOSYS, "PMU disabled at compile time or unsupported OS"});
    } catch (...) {
        return std::unexpected(PmuError{ENOSYS, {}});
    }
#endif
}

PmuProbeResult PerfCounterGroup::probe() noexcept {
    auto res = open();
    if (res.has_value()) {
        return PmuProbeResult{.available = true, .reason = "ok"};
    }
    return PmuProbeResult{.available = false, .reason = std::move(res.error().message)};
}

void PerfCounterGroup::start() noexcept {
#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)
    if (leader_fd_ < 0) {
        return;
    }
    ::ioctl(leader_fd_, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);
    ::ioctl(leader_fd_, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP);
#endif
}

std::expected<PerfSample, PmuError> PerfCounterGroup::stop() noexcept {
#if defined(SORTBENCH_HAS_PMU) && defined(__linux__)
    if (leader_fd_ < 0) {
        try {
            return std::unexpected(PmuError{EBADF, "PerfCounterGroup is not open"});
        } catch (...) {
            return std::unexpected(PmuError{EBADF, {}});
        }
    }

    ::ioctl(leader_fd_, PERF_EVENT_IOC_DISABLE, PERF_IOC_FLAG_GROUP);

    struct GroupReadEntry {
        std::uint64_t value;
        std::uint64_t id;
    };
    struct GroupReadFormat {
        std::uint64_t nr;
        GroupReadEntry values[4];
    };

    GroupReadFormat buf{};
    const ssize_t bytes = ::read(leader_fd_, &buf, sizeof(buf));
    if (bytes < static_cast<ssize_t>(sizeof(std::uint64_t))) {
        const int err = errno;
        try {
            return std::unexpected(PmuError{
                err, std::string{"Failed reading perf counter group: "} + std::strerror(err)});
        } catch (...) {
            return std::unexpected(PmuError{err, {}});
        }
    }

    PerfSample sample;
    const std::uint64_t count = buf.nr <= 4U ? buf.nr : 4U;
    for (std::uint64_t i = 0; i < count; ++i) {
        const auto [val, id] = buf.values[i];
        if (id == cycles_id_) {
            sample.cycles = val;
        } else if (id == instr_id_) {
            sample.instructions = val;
        } else if (cache_fd_ >= 0 && id == cache_id_) {
            sample.llc_misses = val;
        } else if (branch_fd_ >= 0 && id == branch_id_) {
            sample.branch_misses = val;
        }
    }

    sample.ipc = sample.cycles > 0
                     ? static_cast<double>(sample.instructions) / static_cast<double>(sample.cycles)
                     : 0.0;
    return sample;
#else
    try {
        return std::unexpected(PmuError{ENOSYS, "PMU disabled at compile time or unsupported OS"});
    } catch (...) {
        return std::unexpected(PmuError{ENOSYS, {}});
    }
#endif
}

} // namespace sortbench
