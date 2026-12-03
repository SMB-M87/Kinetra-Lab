#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/box_route.h>
#include <kinetra/simulation/navigation.h>

#include <algorithm>
#include <cstddef>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// How far beyond touching a stationary mover, in millimeters per axis, a refined route
/// passes its corners.
constexpr float corner_margin_mm = 3;
/// The most nodes a refined route's search may hold: dense blueprints fail the refinement
/// instead of creating an unbounded graph.
constexpr std::size_t refine_node_budget = 256;

/// `route` of mover `m`, refined around the rectangular footprints `obstacles` through their
/// corners where one is in the way (kinetra::route_around_boxes), or an empty route. Grid
/// waypoints keep the route's topology; the corners allow tight aisle entries that a cell
/// center or a conservative circular recovery envelope cannot fit.
std::vector<Vec2> refine_route(const FloorPlan &floor, const Mover &m, std::span<const Vec2> route,
                               std::span<const Body *const> obstacles) {
    return route_around_boxes(floor.grid(), m.body.position, route, obstacles,
                              {.half_extents = m.body.half_extents,
                               .clearance = clearance,
                               .corner_margin = {corner_margin_mm, corner_margin_mm},
                               .max_nodes = refine_node_budget});
}

/// The grid route of plan_route, refined around stationary movers where needed.
std::vector<Vec2> grid_route(const FloorPlan &floor, const Fleet &fleet, std::size_t mover, Vec2 target,
                             bool require_departure, std::uint64_t obstruction_steps) {
    const auto &m = fleet.movers[mover];
    auto route = floor.grid().path(m.body.position, target, m.body.half_extents);
    if (route.empty() || (!require_departure && distance(target, m.parking) > same_point_mm &&
                          fleet.progress[mover].no_progress < obstruction_steps))
        return route;
    std::vector<const Body *> obstacles;
    for (std::size_t j = 0; j < fleet.movers.size(); ++j) {
        const auto &other = fleet.movers[j];
        if (j != mover &&
            (!other.moving() || other.operator_held || fleet.progress[j].no_progress >= obstruction_steps))
            obstacles.push_back(&other.body);
    }
    auto refined = refine_route(floor, m, route, obstacles);
    if (refined.empty() && !require_departure)
        return route;
    return refined;
}
} // namespace
std::vector<Vec2> plan_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 target, bool require_departure) {
    auto route = grid_route(floor, fleet, mover, target, require_departure, motion.obstruction);
    // Without path planning the grid still decides reachability and, for a departure,
    // whether stationary movers leave a way out; only the route followed is direct.
    if (!motion.settings.path_planning && !route.empty())
        return {target};
    return route;
}
std::vector<Vec2> clearance_route(const FloorPlan &floor, const Mover &m, Vec2 target,
                                  std::span<const Body *const> obstacles, bool planning) {
    const auto &grid = floor.grid();
    if (grid.clear(m.body.position, target, m.body.half_extents)) {
        const std::vector<Vec2> direct{target};
        if (std::none_of(obstacles.begin(), obstacles.end(), [&](const Body *other) {
                return swept_box_overlaps(m.body.position, target, m.body.half_extents + clearance, *other);
            }))
            return direct;
    }
    if (!planning)
        return {};
    const auto route = grid.path(m.body.position, target, m.body.half_extents);
    if (route.empty())
        return {};
    return refine_route(floor, m, route, obstacles);
}
bool enclosed(const FloorPlan &floor, const Fleet &fleet, std::size_t mover, std::span<const Vec2> goals) {
    std::vector<const Body *> obstacles;
    for (std::size_t j = 0; j < fleet.movers.size(); ++j)
        if (j != mover)
            obstacles.push_back(&fleet.movers[j].body);
    return !goals.empty() && std::none_of(goals.begin(), goals.end(), [&](Vec2 goal) {
        return !clearance_route(floor, fleet.movers[mover], goal, obstacles, true).empty();
    });
}
void recover_route(const FloorPlan &floor, Fleet &fleet, std::size_t mover) {
    auto &m = fleet.movers[mover];
    std::vector<Body> obstacles;
    for (int id = 0; id < floor.grid().width() * floor.grid().height(); ++id) {
        if (!floor.grid().blocked(id))
            continue;
        Body b;
        b.shape = Shape::box;
        b.motion = Motion::fixed;
        b.position = floor.grid().center(id);
        b.half_extents = floor.cell_size() / 2;
        obstacles.push_back(b);
    }
    for (const auto &other : fleet.movers)
        if (&other != &m) {
            auto b = other.body;
            b.motion = Motion::fixed;
            obstacles.push_back(b);
        }
    const float radius = std::max(m.body.half_extents.x, m.body.half_extents.y) + 3;
    // Plan in resolution-sized units: millimeter-scale factory routes otherwise
    // exceed Navigation's spatial query budget even on a modest factory grid.
    const float scale = std::min(floor.cell_size().x, floor.cell_size().y) / 4;
    for (auto &obstacle : obstacles) {
        obstacle.position = obstacle.position / scale;
        obstacle.half_extents = obstacle.half_extents / scale;
    }
    Navigation navigation(1, radius / scale);
    navigation.rebuild({{0, 0}, floor.dimension() / scale}, obstacles);
    auto route = navigation.path(m.body.position / scale, m.destination / scale);
    for (auto &point : route)
        point = point * scale;
    if (!route.empty() && distance(route.back(), m.destination) < same_point_mm) {
        m.route.follow(std::move(route));
        m.detour = true;
    }
    fleet.progress[mover].no_progress = 0;
    fleet.progress[mover].best_remaining = polyline_length(m.body.position, m.route.route());
}
} // namespace i4sim::detail
