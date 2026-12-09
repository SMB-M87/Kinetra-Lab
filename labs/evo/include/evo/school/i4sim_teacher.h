#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace evo::school {

/// Tribe inherited by the descendants of graduates from i4sim.
inline constexpr std::uint8_t i4sim_tribe = 2;

/// A lesson source in the bundled i4sim catalog.
enum class I4simShowcase { junction_crossing, corridor_passing, predictive_passing, h_crossing };

/// One blueprint of the i4sim lab to watch.
struct I4simCourse {
    /// The blueprint, relative to i4sim's bundled catalog (i4sim::default_blueprint_directory()),
    /// such as "showcase/junction-crossing.json" or "3840x2400.json".
    std::string blueprint{"showcase/junction-crossing.json"};
    /// Seed of i4sim's simulation, which seeds its workload.
    std::uint32_t seed{1};
    /// Simulated seconds to watch, positive; a run that reaches its blueprint's time cap ends
    /// sooner.
    double seconds{20};
    /// Factor of the movers' top speed (i4sim's MotionSettings::speed), positive; one keeps
    /// the blueprint's own.
    double speed{1};
    /// Whether each lesson carries its encounter (Lesson::encounter): the mover its steering
    /// answered, as i4sim's debug layer AIDS shows it (i4sim::MoverAids::encounter).
    bool encounters{};
};

/// Watches the movers of an i4sim blueprint from outside and returns what they did as
/// lessons, as watch_demo() does for Demo's agents: every tenth of a second, rounded to whole
/// factory ticks, for every mover under way, what a creature in its place would sense and the
/// velocity change it then made, in its own frame, as a share of i4sim's largest. A mover's
/// attractor is the next waypoint of its route, or its destination; its neighbors are the
/// other movers, its obstacles the floor's border walls.
///
/// The blueprint runs as a session of it does: a showcase with its scenario applied (a
/// shuttle turns its movers; a restarting scene is built again once all its movers stand, as
/// its session does), a factory floor with its workload. i4sim is only read through its
/// public headless interface. Throws std::invalid_argument for nonpositive seconds, and
/// std::runtime_error if the blueprint or its scenario cannot be loaded or applied.
Lessons watch_i4sim(const I4simCourse &course, SenseRange range = {});

/// The showcase scenes of i4sim's catalog, as I4simCourse::blueprint names them.
std::span<const std::string_view> i4sim_showcases();
/// The factory floors of i4sim's catalog, as I4simCourse::blueprint names them.
std::span<const std::string_view> i4sim_floors();

/// Watches one headless shuttle showcase for `seconds` simulated seconds or until its time
/// cap. Returns complete decision windows for movers with a goal at the start of the window.
/// Throws std::invalid_argument for zero seconds or an unknown showcase, and std::runtime_error
/// if its bundled blueprint or scenario cannot be loaded or applied.
Lessons watch_i4sim(I4simShowcase showcase, std::uint32_t seed, unsigned seconds, SenseRange range = {});

} // namespace evo::school
