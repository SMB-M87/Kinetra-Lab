#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/route_follower.h>
#include <limits>
#include <vector>

namespace dotio {
class Grid;

/// The settings of every enemy's kinetra::RouteFollower (Enemy::route). The AI decides when
/// to plan: it plans with plan_route() or plan_shelter() itself and starts a trip with
/// RouteFollower::follow(route) only for a route it found, except that an enemy whose
/// passing plan ended follows its new plan even when it is empty, which stops it. So the
/// replan time never runs out and the replan policies never apply. A trip ends when the
/// enemy passes its last waypoint by PassWithin: the AI then stops the follower, so there is
/// no arrival distance. While an enemy follows a trip, its route therefore has a waypoint
/// left and the goal is the route's last waypoint.
inline constexpr kinetra::RouteFollowerSettings route_settings{
    .replan_interval = std::numeric_limits<float>::infinity(),
    .arrival_distance = 0,
    .replan_goal = kinetra::ReplanGoal::kept,
    .failed_replan = kinetra::FailedReplan::keeps_route};

/// Dotio's target policy for a kinetra::RouteFollower, in legacy pixels: the next waypoint is
/// passed once the enemy is closer to it than `reach`, and the one after it taken. After the
/// last one is passed the route is empty, and the enemy still steers toward that last
/// waypoint for this update. Waypoints in sight are not skipped: an enemy follows its route
/// cell by cell.
struct PassWithin {
    float reach;

    /// Erases the waypoint passed from the front of `route`, which has one left, and returns
    /// the point to steer toward.
    kinetra::Vec2 operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const;
};

/// The cheapest route over the free cells of `grid` from `from` to `to`, both in legacy
/// pixels, as the waypoints after `from`: the centers of the cells between them, then `to`
/// itself. Eight neighbors per cell; a diagonal step needs both cells beside it free. Empty
/// when either point lies in a wall or outside the grid, or no route exists.
std::vector<kinetra::Vec2> plan_route(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 to);

/// A route from `from` to a shelter from `player`, both in legacy pixels: the recovery
/// state's search for a place to reload out of sight.
///
/// The search spreads from the enemy's cell in order of route cost, entering only cells on
/// the side of the player it started on (the half-planes through the player's cell that
/// contain the enemy's cell) and more than one cell away from the player. A cell is out of
/// sight when the line from its center to `player` meets a wall. Counting out-of-sight cells
/// in that order, the start's own cell included, the route ends at the center of the first
/// one whose count exceeds `fear`, so a more fearful enemy runs further. Empty when there is
/// no such cell.
std::vector<kinetra::Vec2> plan_shelter(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 player,
                                        float fear);
} // namespace dotio
