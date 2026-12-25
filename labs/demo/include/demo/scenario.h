#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace demo {
inline constexpr int default_agent_count = 48;
enum class Scenario {
    terrain,
    gravity,
    maze,
    doorway,
    corridor,
    crossing,
    circle,
    bottleneck,
    chaos,
    fleet,
    swarm,
    rally,
    rush_hour
};

std::vector<std::string> scenario_labels();
std::string scenario_choices();
std::string_view scenario_label(Scenario scenario);
std::string_view scenario_name(Scenario scenario);
std::string_view scenario_summary(Scenario scenario);
Scenario scenario_at(std::size_t index);
Scenario parse_scenario(std::string_view name);
}
