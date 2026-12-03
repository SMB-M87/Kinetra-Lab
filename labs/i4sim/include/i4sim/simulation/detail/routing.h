#pragma once
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <cstddef>
#include <span>
#include <vector>

namespace i4sim::detail {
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
/// movers, when one reaches the destination, and marks it as a detour. Resets the progress
/// measurement either way.
void recover_route(const FloorPlan &floor, Fleet &fleet, std::size_t mover);
} // namespace i4sim::detail
