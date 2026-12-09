#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace evo::school {

/// One scenario of the Demo lab to watch.
struct DemoCourse {
    /// The scenario by Demo's command-line name (demo::parse_scenario), such as "crossing".
    std::string scenario{"crossing"};
    /// Seed of Demo's simulation.
    std::uint32_t seed{1};
    /// Simulated seconds to watch, positive.
    double seconds{30};
    /// Factors of the agents' top speed, separation weight and avoidance horizon (Demo's
    /// `tuning().motion`), positive; one keeps Demo's own.
    float speed{1}, separation{1}, horizon{1};
    /// Agents Demo scatters at the start (demo::Simulation's count), from 0 to 300. Only the
    /// terrain sandbox is populated this way; an authored scene keeps its own agents.
    int agents{0};
    /// Whether each lesson carries its encounter (Lesson::encounter): the neighbor the agent's
    /// steering answered, as Demo's debug layer AIDS shows it (demo::MotionAids::encounter).
    bool encounters{};
};

/// Every scenario of Demo with agents, by its command-line name (demo::parse_scenario): the
/// scenes in which agents head for goals past each other and past walls, the maze, the fleet
/// and the terrain sandbox among them. Gravity, a scene of falling shapes without agents, is
/// not one of them.
std::span<const std::string_view> demo_scenarios();

/// Watches the steering agents of a Demo scenario from outside and returns what they did as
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

} // namespace evo::school
