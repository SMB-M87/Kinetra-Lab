#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace demo {
/// Initial agents of a Demo started without an --agents option.
inline constexpr int default_agent_count = 48;
/// Demo environments in launcher order. Terrain runs the streamed sandbox; from Maze on, every
/// scenario is a showcase whose agents repeat their motion on their own.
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
    rally
};

/// Scenario labels in launcher order.
std::vector<std::string> scenario_labels();
/// The display label, or std::out_of_range for an invalid scenario.
std::string_view scenario_label(Scenario scenario);
/// One line on what the scenario shows, for the launcher's preview card; std::out_of_range for
/// an invalid scenario.
std::string_view scenario_summary(Scenario scenario);
/// Resolves a menu index; throws std::out_of_range if no scenario has that index.
Scenario scenario_at(std::size_t index);
/// Resolves a lowercase CLI name; throws std::invalid_argument for unknown names.
Scenario parse_scenario(std::string_view name);
} // namespace demo
