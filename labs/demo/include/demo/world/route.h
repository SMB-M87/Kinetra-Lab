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

/// How a trip plans and follows its route (#247): over `navigation`, smoothed by
/// kinetra::smooth_path() with `smoothing` unless its method is none, and steered by pure
/// pursuit instead of kinetra::route_target() when `pursuit` holds. Each plan adds its
/// smoothing's fallbacks to `fallbacks` and one to `plans` when they are not null. Refers to
/// `navigation`, `fallbacks` and `plans`, which must outlive the planners and policies made
/// from it.
struct RoutePlanning {
    const kinetra::Navigation &navigation;
    /// The method none, the default, plans exactly as Navigation::path() does.
    kinetra::PathSmoothingSettings smoothing{
        .method = kinetra::PathSmoothing::none, .spacing = 1, .grid = {{0, 0}, {1, 1}}};
    bool pursuit{};
    int *fallbacks{};
    int *plans{};
};

/// The planning `paths` asks for over `navigation` with its corridor raster `grid` (see
/// TerrainStreamer::corridor_grid()): samples of a curve half a resolution apart, which is
/// `length_scale`, a fillet of the turn radius of `motion`'s top speed and acceleration, and
/// fallbacks counted in `fallbacks`. With smoothing off, `grid` and `motion` are not read.
inline RoutePlanning route_planning(const kinetra::Navigation &navigation, kinetra::CorridorGrid grid,
                                    const PathSettings &paths, const MotionTuning &motion, float length_scale,
                                    int *fallbacks, int *plans = nullptr) {
    RoutePlanning planning{
        .navigation = navigation, .pursuit = paths.pursuit, .fallbacks = fallbacks, .plans = plans};
    if (paths.smoothing == kinetra::PathSmoothing::none)
        return planning;
    planning.smoothing = {.method = paths.smoothing,
                          .spacing = 0.5f * length_scale,
                          .grid = grid,
                          .fillet_radius = kinetra::turn_radius(motion.max_speed, motion.max_acceleration)};
    return planning;
}

/// The planner that the player's walk and every trip of an agent give their
/// kinetra::RouteFollower: Navigation::path() on the planning's navigation, which ends a route
/// beside an occupied goal, smoothed as the planning asks. Refers to what `planning` refers to.
inline auto route_planner(const RoutePlanning &planning) {
    return [planning](kinetra::Vec2 from, kinetra::Vec2 to) {
        auto route = planning.navigation.path(from, to);
        if (planning.plans)
            ++*planning.plans;
        if (planning.smoothing.method == kinetra::PathSmoothing::none)
            return route;
        const auto &navigation = planning.navigation;
        const auto clear = [&navigation](kinetra::Vec2 a, kinetra::Vec2 b) { return navigation.clear(a, b); };
        // A start inside an obstacle's clearance envelope departs outward first (Navigation::
        // path()); that leg stays as planned, and smoothing starts where it ends, so no curve
        // bends back toward the surface the mover leaves.
        const bool departs = route.size() > 1 && !navigation.clear(from, from);
        const kinetra::Vec2 start = departs ? route.front() : from;
        auto path =
            kinetra::smooth_path(start, std::span(route).subspan(departs ? 1 : 0), clear, planning.smoothing);
        if (planning.fallbacks)
            *planning.fallbacks += path.fallbacks;
        if (departs)
            path.waypoints.insert(path.waypoints.begin(), route.front());
        return std::move(path.waypoints);
    };
}

/// route_planner() of `navigation` without smoothing. Refers to `navigation`, which must
/// outlive the call it is passed to.
inline auto route_planner(const kinetra::Navigation &navigation) {
    return route_planner(RoutePlanning{.navigation = navigation});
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

/// The target policy of `planning`: visible_route_target(), or with `pursuit`
/// kinetra::pursuit_target() with the same look-ahead.
inline auto route_target(const RoutePlanning &planning, float length_scale = 1) {
    return [&navigation = planning.navigation, pursuit = planning.pursuit,
            lookahead = 2 * length_scale](kinetra::Vec2 position, std::vector<kinetra::Vec2> &route) {
        return pursuit ? kinetra::pursuit_target(position, route, lookahead)
                       : kinetra::route_target(position, route, navigation, lookahead);
    };
}

/// `settings` with its arrival distance times `length_scale`.
constexpr kinetra::RouteFollowerSettings scaled(kinetra::RouteFollowerSettings settings, float length_scale) {
    settings.arrival_distance *= length_scale;
    return settings;
}

} // namespace demo
