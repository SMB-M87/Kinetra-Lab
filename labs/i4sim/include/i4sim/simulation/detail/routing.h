#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/weighted_grid.h>

#include <cstddef>
#include <span>
#include <vector>

namespace i4sim::detail {
/// The shortcut of a PassWithinReach that allows every one.
struct AnyShortcut {
    bool operator()(std::span<const kinetra::Vec2>) const { return true; }
};
/// i4sim's waypoint rule, a target policy of kinetra::RouteFollower: a mover at `position`
/// passes the next waypoint of `route` while another one follows it, it lies within
/// `reach` (waypoint_reach_mm in world units) of the next one, the leg from `position` to the one after it is
/// clear for its footprint `half_extents` on `grid`, and `shortcut` allows the waypoints that would remain.
/// Returns the next waypoint left. It never passes the last waypoint, and never one out of reach: waypoints
/// in sight are not skipped. `route` must hold a waypoint.
template <class Shortcut = AnyShortcut> struct PassWithinReach {
    const kinetra::WeightedGrid &grid;
    kinetra::Vec2 half_extents;
    /// waypoint_reach_mm in world units: `PerTickSettings::scaled(waypoint_reach_mm)`.
    float reach;
    /// Called with the waypoints after the next one, at least one; true allows passing it.
    Shortcut shortcut{};

    kinetra::Vec2 operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const {
        while (route.size() > 1 && kinetra::distance(position, route.front()) < reach &&
               grid.clear(position, route[1], half_extents) &&
               shortcut(std::span<const kinetra::Vec2>(route).subspan(1)))
            route.erase(route.begin());
        return route.front();
    }
};
template <class Shortcut>
PassWithinReach(const kinetra::WeightedGrid &, kinetra::Vec2, float, Shortcut) -> PassWithinReach<Shortcut>;

/// Plans a grid route for `mover` to `destination`; empty when there is none.
///
/// A plain grid route is returned unless the mover departs (`require_departure`), returns
/// to its own parking place, or has made no progress for `obstruction_seconds`. Then the
/// route is checked against every stationary or obstructed mover and, when one is in the
/// way, refined through the corners around those movers. With `require_departure`, a route
/// that cannot be cleared is empty; otherwise the plain grid route is kept.
///
/// With `motion.settings.path_planning` off, the grid route still decides whether the destination
/// is reachable (and, with `require_departure`, whether the mover can depart), but the route
/// returned is the destination alone: the mover steers straight at it.
std::vector<Vec2> plan_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 destination, bool require_departure = false);

/// Finds a route with the mover's full static clearance and clearance from every given
/// body. Returns empty if the bounded search cannot confirm a route. With planning off,
/// only the direct leg is considered.
std::vector<Vec2> clearance_route(const FloorPlan &floor, const Mover &mover, Vec2 target,
                                  std::span<const kinetra::Body *const> obstacles, bool planning);

/// Whether `mover` has no clearance route (see clearance_route) to any of `goals` while every
/// other mover of `fleet` stands where it is now. False for no goals.
bool enclosed(const FloorPlan &floor, const Fleet &fleet, std::size_t mover, std::span<const Vec2> goals);
/// Replaces the route of `mover` with a Navigation route around blocked cells and all other
/// movers, when one reaches the destination (within `motion.same_point()`), and marks it as a
/// detour. Resets the progress measurement either way.
void recover_route(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::size_t mover);
} // namespace i4sim::detail
