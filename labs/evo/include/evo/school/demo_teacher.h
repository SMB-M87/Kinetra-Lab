#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace evo::school {

/// One showcase of the Demo lab to watch.
struct DemoCourse {
    /// The showcase by Demo's command-line name (demo::parse_scenario), such as "crossing".
    std::string scenario{"crossing"};
    /// Seed of Demo's simulation.
    std::uint32_t seed{1};
    /// Simulated seconds to watch, positive.
    double seconds{30};
};

/// The showcases of the lab's curriculum at Demo, by Demo's command-line names: open scenes
/// in which agents head for a goal past each other and past walls.
std::span<const std::string_view> demo_showcases();

/// Watches the steering agents of a Demo showcase from outside and returns what they did as
/// lessons: ten times per simulated second, for every awake agent, what a creature in its
/// place would sense (evo::sense) and the acceleration the agent then made over the next
/// tenth of a second, in its own frame, as a share of Demo's largest acceleration.
///
/// The agent's attractor is the next waypoint of its route, or its goal without a route; its
/// neighbors are the other moving bodies, its obstacles the fixed ones. An agent that stands
/// still before and after a lesson gives none.
///
/// Demo is only read: the function runs a simulation of its own through Demo's public
/// headless interface, as a session without input does, and changes nothing of Demo. The
/// lessons follow Demo's behavior, so they change when Demo's steering does.
/// Throws std::invalid_argument for an unknown scenario or nonpositive seconds.
Lessons watch_demo(const DemoCourse &course, SenseRange range = {});

/// The lab's own curriculum at Demo: watch_demo() of each showcase of demo_showcases() in
/// turn, with Demo's seed `seed`, their lessons one after another.
Lessons watch_demo_showcases(std::uint32_t seed, SenseRange range = {});

} // namespace evo::school
