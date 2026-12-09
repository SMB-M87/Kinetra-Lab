#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

/// Simulated seconds of each Demo scenario a pupil watches.
inline constexpr double demo_seconds = 30;
/// Simulated seconds of each Dotio difficulty a pupil watches.
inline constexpr double dotio_seconds = 120;
/// Simulated seconds of each i4sim showcase and floor a pupil watches.
inline constexpr double i4sim_seconds = 20;

/// The lab's curriculum at Demo: a subject per scenario of demo_scenarios(), each watched
/// (watch_demo) for demo_seconds with Demo's seed `seed`, each of weight one.
Curriculum demo_curriculum(std::uint32_t seed, SenseRange range = {});

/// The lab's curriculum at Dotio: a subject per difficulty, easy, medium and hard, each a game
/// of dotio_seconds (watch_dotio) with Dotio's seed `seed`, each of weight one.
Curriculum dotio_curriculum(std::uint32_t seed, SenseRange range = {});

/// The lab's curriculum at i4sim: a subject per showcase of i4sim_showcases() and per floor
/// of i4sim_floors(), each watched (watch_i4sim) for i4sim_seconds with i4sim's seed `seed`,
/// each of weight one. Throws as watch_i4sim() does when the bundled blueprints are not
/// beside the program.
Curriculum i4sim_curriculum(std::uint32_t seed, SenseRange range = {});

} // namespace evo::school
