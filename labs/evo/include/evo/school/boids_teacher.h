#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

/// A scene of flocks to watch: Reynolds' boids (#633) in a walled square arena.
struct BoidsCourse {
    /// Seed of the scene: where each flock starts and which way it heads.
    std::uint32_t seed{1};
    /// Simulated seconds to watch, positive.
    double seconds{30};
    /// Flocks, and boids in each, at least one of each and at most boids_limit boids together.
    int flocks{3}, boids{16};
};

/// The most boids of a BoidsCourse.
inline constexpr int boids_limit = 256;

/// Watches the boids of a scene of flocks and returns what they did as lessons, as
/// watch_demo() does for Demo's agents: ten times per simulated second, for every boid, what a
/// creature in its place would sense and the velocity change it then made over the next tenth
/// of a second, in its own frame, as a share of its largest acceleration.
///
/// Each flock starts bunched up in a place of its own, all its boids heading one way, both
/// drawn from the course's seed. Every tick a boid steers by Kinetra's flocking rules
/// (kinetra::flock_forces(): separation, alignment and cohesion over the boids within its
/// flock radius, of any flock) and by kinetra::contain() within the arena, at sixty ticks a
/// second. A boid heads for no point of its own: it has no attractor; its neighbors are the
/// other boids, all its kin, and its obstacles the arena's walls. Only + - * / and square
/// roots move the scene, so the same course gives the same lessons on every platform. Throws
/// std::invalid_argument for nonpositive seconds or a count of flocks or boids out of range.
Lessons watch_boids(const BoidsCourse &course, SenseRange range = {});

} // namespace evo::school
