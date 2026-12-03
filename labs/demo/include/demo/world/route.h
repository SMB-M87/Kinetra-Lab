#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/route_follower.h>

#include <vector>

namespace demo {

/// The planner that the player's walk and every trip of an agent give their
/// kinetra::RouteFollower: Navigation::path() on `navigation`, which ends a route beside an
/// occupied goal. Refers to `navigation`, which must outlive the call it is passed to.
inline auto route_planner(const kinetra::Navigation &navigation) {
    return [&navigation](kinetra::Vec2 from, kinetra::Vec2 to) { return navigation.path(from, to); };
}

/// The target policy that goes with route_planner(): kinetra::route_target() on
/// `navigation`, which skips the waypoints in sight and looks two units along the next leg.
/// kinetra::route_target() over `navigation` with its lookahead of 2 units times
/// `length_scale`, the simulation's (Simulation's `length_scale`).
inline auto visible_route_target(const kinetra::Navigation &navigation, float length_scale = 1) {
    return [&navigation, lookahead = 2 * length_scale](kinetra::Vec2 position,
                                                       std::vector<kinetra::Vec2> &route) {
        return kinetra::route_target(position, route, navigation, lookahead);
    };
}

/// `settings` with its arrival distance times `length_scale`.
constexpr kinetra::RouteFollowerSettings scaled(kinetra::RouteFollowerSettings settings, float length_scale) {
    settings.arrival_distance *= length_scale;
    return settings;
}

} // namespace demo
