#pragma once

#include "evo/lessons.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/senses.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace evo::school {

/// Cells of its matrix of variations a subject is watched in: the first is the lab's own
/// scene on the run's seed, the others are drawn.
inline constexpr std::size_t cells_per_subject = 3;
/// The factors a variation draws from, for each of its axes: lower, the lab's own, higher.
inline constexpr std::array<float, 3> variation_factors{0.75f, 1.f, 1.25f};
/// The agents Demo's terrain sandbox may start with in a drawn cell; the lab's own cell
/// starts with none, as the school always did.
inline constexpr std::array<int, 3> terrain_agents{0, 24, 48};

/// Simulated seconds of each cell of a Demo scenario a pupil watches.
inline constexpr double demo_seconds = 15;
/// Simulated seconds of each cell of a Dotio difficulty a pupil watches.
inline constexpr double dotio_seconds = 60;
/// Simulated seconds of each cell of an i4sim showcase or floor a pupil watches.
inline constexpr double i4sim_seconds = 10;

/// The cells of Demo's `scenario`, the subject at `place` in demo_scenarios(), for the run's
/// `seed`: cells_per_subject courses of demo_seconds. The first is Demo's own on `seed`; each
/// other draws a seed of Demo's and a factor of variation_factors for its speed, separation
/// and horizon, and for the terrain sandbox a count of terrain_agents. The draws come from a
/// stream of their own for the lab, the seed and the place, not from the pupil's; the same
/// arguments give the same cells.
std::vector<DemoCourse> demo_cells(std::string_view scenario, std::size_t place, std::uint32_t seed);
/// The cells of Dotio's `difficulty` for the run's `seed`, as demo_cells() draws them: games
/// of dotio_seconds with a drawn seed and factors of its speed and its enemies.
std::vector<DotioCourse> dotio_cells(DotioDifficulty difficulty, std::uint32_t seed);
/// The cells of i4sim's `blueprint`, the subject at `place` in i4sim_showcases() followed
/// by i4sim_floors(), for the run's `seed`, as demo_cells() draws them: i4sim_seconds with a
/// drawn seed and a factor of the movers' speed.
std::vector<I4simCourse> i4sim_cells(std::string_view blueprint, std::size_t place, std::uint32_t seed);

/// The lab's curriculum at Demo: a subject per scenario of demo_scenarios(), of weight one,
/// whose lessons are those of its demo_cells() one after another (watch_demo).
Curriculum demo_curriculum(std::uint32_t seed, SenseRange range = {});

/// The lab's curriculum at Dotio: a subject per difficulty, easy, medium and hard, of weight
/// one, whose lessons are those of its dotio_cells() (watch_dotio).
Curriculum dotio_curriculum(std::uint32_t seed, SenseRange range = {});

/// The lab's curriculum at i4sim: a subject per showcase of i4sim_showcases() and per floor
/// of i4sim_floors(), of weight one, whose lessons are those of its i4sim_cells()
/// (watch_i4sim). Throws as watch_i4sim() does when the bundled blueprints are not beside the
/// program.
Curriculum i4sim_curriculum(std::uint32_t seed, SenseRange range = {});

} // namespace evo::school
