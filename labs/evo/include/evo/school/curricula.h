#pragma once

#include "evo/lessons.h"
#include "evo/school/boids_teacher.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/senses.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace evo::school {

/// Cells of its matrix of variations a subject is watched in unless a run says otherwise: one,
/// the lab's own scene alone, until the version's measurements show that the matrix helps.
inline constexpr std::size_t default_cells = 1;
/// The most cells a subject is watched in.
inline constexpr std::size_t most_cells = 8;
/// The weight of a lesson's encounter beside its action when a mind's school reads the labs'
/// debug layers (Watching::encounters, Schooling::attention_weight).
inline constexpr float encounter_weight = 0.5f;

/// How a school's pupils watch the labs.
struct Watching {
    /// Cells of its matrix of variations each subject is watched in, 1 to most_cells.
    std::size_t cells{default_cells};
    /// Whether the lessons carry the encounter of the labs' debug layer AIDS (#633), which a
    /// mind's school then teaches its attention with encounter_weight: the neighbor that Demo's
    /// agent or i4sim's mover steered around (DemoCourse::encounters,
    /// I4simCourse::encounters). Dotio shows none. Off by default, which leaves every lesson
    /// and pupil as it was.
    bool encounters{};
    /// Whether Demo's curriculum holds a subject of Reynolds' flocks besides its scenarios,
    /// "boids" (watch_boids()), of weight one (#633). Off by default, which leaves every
    /// subject and pupil as it was.
    bool boids{};
};

/// The factors a variation draws from, for each of its axes: lower, the lab's own, higher.
inline constexpr std::array<float, 3> variation_factors{0.75f, 1.f, 1.25f};
/// The agents Demo's terrain sandbox may start with in a drawn cell; the lab's own cell
/// starts with none, as the school always did.
inline constexpr std::array<int, 3> terrain_agents{0, 24, 48};

/// Simulated seconds a pupil watches of a Demo scenario, a Dotio difficulty, and an i4sim
/// showcase or floor, when it watches the lab's own scene alone; in a matrix of more cells it
/// watches each cell for half as long.
inline constexpr double demo_seconds = 30, dotio_seconds = 120, i4sim_seconds = 20;

/// Seconds of each of `cells` cells of a subject whose own scene alone is watched for
/// `seconds`: all of them for one cell, half of them each for more.
constexpr double cell_seconds(double seconds, std::size_t cells) {
    return cells == 1 ? seconds : seconds / 2;
}

/// The `cells` cells of Demo's `scenario`, the subject at `place` in demo_scenarios(), for the
/// run's `seed`, each of cell_seconds(demo_seconds, cells). The first is Demo's own on `seed`; each
/// other draws a seed of Demo's and a factor of variation_factors for its speed, separation
/// and horizon, and for the terrain sandbox a count of terrain_agents. The draws come from a
/// stream of their own for the lab, the seed and the place, not from the pupil's; the same
/// arguments give the same cells, and fewer cells the first of them. Throws
/// std::invalid_argument for no cells or more than most_cells.
std::vector<DemoCourse> demo_cells(std::string_view scenario, std::size_t place, std::uint32_t seed,
                                   std::size_t cells);
/// The cells of Dotio's `difficulty` for the run's `seed`, as demo_cells() draws them: games
/// with a drawn seed and factors of its speed and its enemies.
std::vector<DotioCourse> dotio_cells(DotioDifficulty difficulty, std::uint32_t seed, std::size_t cells);
/// The cells of i4sim's `blueprint`, the subject at `place` in i4sim_showcases() followed
/// by i4sim_floors(), for the run's `seed`, as demo_cells() draws them: with a drawn seed and
/// a factor of the movers' speed.
std::vector<I4simCourse> i4sim_cells(std::string_view blueprint, std::size_t place, std::uint32_t seed,
                                     std::size_t cells);

/// The lab's curriculum at Demo: a subject per scenario of demo_scenarios(), of weight one,
/// whose lessons are those of its Watching::cells demo_cells() one after another
/// (watch_demo), with their encounters when Watching::encounters asks for them. With one
/// cell, each scenario is watched as itself for demo_seconds. With Watching::boids, a last
/// subject "boids" of weight one: a scene of flocks on `seed` (watch_boids()) for
/// demo_seconds, whatever the cells, without encounters, which flocks do not show.
Curriculum demo_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

/// The lab's curriculum at Dotio: a subject per difficulty, easy, medium and hard, of weight
/// one, whose lessons are those of its Watching::cells dotio_cells() (watch_dotio), never
/// with an encounter.
Curriculum dotio_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

/// The lab's curriculum at i4sim: a subject per showcase of i4sim_showcases() and per floor
/// of i4sim_floors(), of weight one, whose lessons are those of its Watching::cells
/// i4sim_cells() (watch_i4sim), with their encounters as demo_curriculum() has them. Throws as watch_i4sim()
/// does when the bundled blueprints are not beside the program.
Curriculum i4sim_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

} // namespace evo::school
