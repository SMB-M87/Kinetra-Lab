#pragma once

#include "evo/world.h"

#include <array>

namespace evo {

/// The populations the speed table (`kinetra_evo --speed-table`) measures, in creatures.
inline constexpr std::array<int, 4> crowd_populations{100, 300, 1000, 3000};

/// The population the default settings of a meadow feed, about: `crowd_settings()` scales a
/// world by the share of it that a population asks for.
inline constexpr int crowd_reference_population = 100;

/// The settings of a world grown to hold `population` creatures at the density of the lab's
/// own game: `base` with its area, rocks and food (rate, limit, start and the open world's
/// budget of fruit under flow) and, when it settles, its material scaled by `population /
/// crowd_reference_population`, the founders and the population limit set to `population`, and rescue left as
/// it is. Every rule other than the size stays the lab's, so the time a tick takes in it measures what a tick
/// of the lab's own game costs at that population. Throws std::invalid_argument unless `population` is at
/// least one and the scaled settings are valid (World::World).
WorldSettings crowd_settings(WorldSettings base, int population);

} // namespace evo
