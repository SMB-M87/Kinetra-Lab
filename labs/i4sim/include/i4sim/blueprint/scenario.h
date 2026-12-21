#pragma once
#include "i4sim/simulation/simulation.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
struct ScenarioGoal {
    std::string mover;
    Vec2 position;
};
struct ScenarioDisruption {
    double seconds{};
    DisruptionKind kind{DisruptionKind::mover_failure};
    std::string target;
    bool repair{};
};
enum class ScenarioRepeat {
    none,
    shuttle,
    restart,
};
struct Scenario {
    std::string description;
    MotionSettings motion;
    bool workload{true};
    std::vector<ScenarioGoal> goals;
    ScenarioRepeat repeat{ScenarioRepeat::none};
    std::vector<ScenarioDisruption> disruptions;
};
std::optional<Scenario> load_scenario(const std::filesystem::path &path);
MotionSettings parse_motion_settings(std::string_view text, std::string_view where);
void apply_scenario(const Scenario &scenario, Simulation &simulation);
Disruption resolve_disruption(const Simulation &simulation, DisruptionKind kind, std::string_view target,
                              bool repair);
class RestartTimer {
  public:
    bool due(const Simulation &simulation);

  private:
    std::optional<std::uint64_t> settled_;
};
}
