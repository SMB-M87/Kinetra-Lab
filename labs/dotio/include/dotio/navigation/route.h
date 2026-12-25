#pragma once

#include "dotio/difficulty.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/route_follower.h>
#include <limits>
#include <vector>

namespace dotio {
class Grid;

inline constexpr kinetra::RouteFollowerSettings route_settings{
    .replan_interval = std::numeric_limits<float>::infinity(),
    .arrival_distance = 0,
    .replan_goal = kinetra::ReplanGoal::kept,
    .failed_replan = kinetra::FailedReplan::keeps_route};

struct PassWithin {
    float reach;

    kinetra::Vec2 operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const;
};

struct FollowRoute {
    float reach;
    bool pursuit{};
    float lookahead{};

    kinetra::Vec2 operator()(kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) const;
};

kinetra::Vec2 steer_along(kinetra::RouteFollower &route, kinetra::Vec2 position, float delta,
                          const FollowRoute &how);

struct SmoothedRoute {
    std::vector<kinetra::Vec2> waypoints;
    int fallbacks{};
};

SmoothedRoute smooth_route(const Grid &grid, kinetra::Vec2 from, std::vector<kinetra::Vec2> route,
                           const PathSettings &paths, float radius, float fillet_radius);

std::vector<kinetra::Vec2> plan_route(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 to);

std::vector<kinetra::Vec2> plan_shelter(const Grid &grid, kinetra::Vec2 from, kinetra::Vec2 player,
                                        float fear);
}
