// Phase 0 placeholder — JSON/CSV reporter (to be implemented in Phase 4).
#include <nlohmann/json.hpp>

namespace sortbench::report {
int json_reporter_placeholder() {
    nlohmann::json j = {{"status", "phase0"}};
    return static_cast<int>(j.size());
}
} // namespace sortbench::report
