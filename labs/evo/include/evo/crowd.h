#pragma once

#include "evo/world.h"

#include <array>

namespace evo {

inline constexpr std::array<int, 4> crowd_populations{100, 300, 1000, 3000};

inline constexpr int crowd_reference_population = 100;

WorldSettings crowd_settings(WorldSettings base, int population);

}
