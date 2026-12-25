#pragma once

#include "evo/world.h"

#include <kinetra/view/ui/explain.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace evo {

enum class Configuration {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps,
    open_world,
    settlers,
    one_line,
    river
};
inline constexpr std::array<Configuration, 11> configurations{Configuration::meadow,
                                                              Configuration::meadow_with_hunters,
                                                              Configuration::maze,
                                                              Configuration::maze_with_hunters,
                                                              Configuration::rift,
                                                              Configuration::rift_with_tools,
                                                              Configuration::meadow_with_camps,
                                                              Configuration::open_world,
                                                              Configuration::settlers,
                                                              Configuration::one_line,
                                                              Configuration::river};

Configuration configuration_of(const WorldSettings &settings);
bool tells_one_line(const WorldSettings &settings);
std::string_view configuration_label(Configuration configuration);
std::string_view configuration_card(Configuration configuration);
std::string_view world_card(const WorldSettings &settings);
kinetra::ui::ExplainCard world_explain_card(const WorldSettings &settings);

void found_one_line(WorldSettings &settings);
inline constexpr bool launcher_carcasses = false;
void live_as_in_the_launcher(WorldSettings &settings);
WorldSettings one_line_settings();
WorldSettings river_settings();
WorldSettings regions_settings(Region start = Region::meadow);
inline constexpr float one_line_food_per_second = 2;
inline constexpr int one_line_food_at_start = 60, one_line_food_limit = 160;

extern const std::array<std::string_view, 48> line_names;
std::string_view line_name(std::uint32_t seed);
std::string written_name(std::string_view name);
}
