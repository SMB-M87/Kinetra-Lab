#pragma once

#include "demo/world/tuning.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/route_follower.h>

#include <span>
#include <utility>
#include <vector>

namespace demo {

struct RoutePlanning {
    const kinetra::Navigation &navigation;
    kinetra::PathSmoothingSettings smoothing{
        .method = kinetra::PathSmoothing::none, .spacing = 1, .grid = {{0, 0}, {1, 1}}};
    bool pursuit{};
    int *fallbacks{};
    int *plans{};
    int *searches{};
    kinetra::ClearTest body_clear{};
};

inline RoutePlanning route_planning(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid,
                                    const PathSettings &paths, const MotionTuning &motion, float length_scale,
                                    int *fallbacks, int *plans = nullptr, int *searches = nullptr) {
    RoutePlanning planning{.navigation = navigation,
                           .pursuit = paths.pursuit,
                           .fallbacks = fallbacks,
                           .plans = plans,
                           .searches = searches};
    if (paths.smoothing == kinetra::PathSmoothing::none)
        return planning;
    planning.smoothing = {.method = paths.smoothing,
                          .spacing = 0.5f * length_scale,
                          .grid = grid,
                          .fillet_radius = kinetra::turn_radius(motion.max_speed, motion.max_acceleration)};
    return planning;
}

inline auto route_planner(const RoutePlanning &planning) {
    return [&navigation = planning.navigation, smoothing = planning.smoothing, fallbacks = planning.fallbacks,
            plans = planning.plans, searches = planning.searches](kinetra::Vec2 from, kinetra::Vec2 to) {
        auto route = navigation.path(from, to);
        if (plans)
            ++*plans;
        if (searches && (route.empty() || !navigation.clear(from, to)))
            ++*searches;
        if (smoothing.method == kinetra::PathSmoothing::none)
            return route;
        const auto clear = [&navigation](kinetra::Vec2 a, kinetra::Vec2 b) { return navigation.clear(a, b); };
        const bool departs = route.size() > 1 && !navigation.clear(from, from);
        const kinetra::Vec2 start = departs ? route.front() : from;
        auto path = kinetra::smooth_path(start, std::span(route).subspan(departs ? 1 : 0), clear, smoothing);
        if (fallbacks)
            *fallbacks += path.fallbacks;
        if (departs)
            path.waypoints.insert(path.waypoints.begin(), route.front());
        return std::move(path.waypoints);
    };
}

inline auto route_planner(const kinetra::Navigation &navigation) {
    return route_planner(RoutePlanning{.navigation = navigation});
}

inline auto visible_route_target(const kinetra::Navigation &navigation, float length_scale = 1) {
    return [&navigation, lookahead = 2 * length_scale](kinetra::Vec2 position,
                                                       std::vector<kinetra::Vec2> &route) {
        return kinetra::route_target(position, route, navigation, lookahead);
    };
}

inline auto route_target(const RoutePlanning &planning, float length_scale = 1) {
    return [&planning, lookahead = 2 * length_scale](kinetra::Vec2 position,
                                                     std::vector<kinetra::Vec2> &route) {
        if (!planning.pursuit)
            return kinetra::route_target(position, route, planning.navigation, lookahead);
        return planning.body_clear ? kinetra::pursuit_target(position, route, lookahead, planning.body_clear)
                                   : kinetra::pursuit_target(position, route, lookahead);
    };
}

constexpr kinetra::RouteFollowerSettings scaled(kinetra::RouteFollowerSettings settings, float length_scale) {
    settings.arrival_distance *= length_scale;
    return settings;
}

}
