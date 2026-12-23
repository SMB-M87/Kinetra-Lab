#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/box_route.h>
#include <kinetra/simulation/navigation.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float corner_margin_mm = 3;
constexpr std::size_t refine_node_budget = 256;

std::vector<Vec2> refine_route(const FloorPlan &floor, const Mover &m, std::span<const Vec2> route,
                               std::span<const Body *const> obstacles) {
    return route_around_boxes(
        floor.grid(), m.body.position, route, obstacles,
        {.half_extents = m.body.half_extents,
         .clearance = floor.clearance(),
         .corner_margin = Vec2{corner_margin_mm, corner_margin_mm} * floor.length_scale(),
         .max_nodes = refine_node_budget});
}

std::vector<Vec2> grid_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 target, bool require_departure) {
    const auto obstruction_steps = motion.obstruction;
    const auto &m = fleet.movers[mover];
    auto route = floor.grid().path(m.body.position, target, m.body.half_extents, route_ties(motion.settings));
    if (route.empty() ||
        (!require_departure && distance(target, m.parking) > motion.same_point(target, m.parking) &&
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
    if (floor.any_closed()) {
        const auto inside = floor.closed_aisles_at(m.body.position);
        if (floor.crosses_closed(m.body.position, refined, inside) &&
            !floor.crosses_closed(m.body.position, route, inside))
            return route;
    }
    return refined;
}
}
RouteTies route_ties(const MotionSettings &settings) {
    return settings.numerics.route_ties_by_travel ? RouteTies::travel : RouteTies::index;
}
bool leg_open(const FloorPlan &floor, Vec2 position, std::span<const Vec2> remaining) {
    return !floor.any_closed() ||
           !floor.crosses_closed(position, remaining.first(1), floor.closed_aisles_at(position));
}
std::vector<Vec2> plan_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 target, bool require_departure) {
    auto route = grid_route(floor, fleet, motion, mover, target, require_departure);
    if (!motion.settings.path_planning && !route.empty())
        route = {target};
    const auto &position = fleet.movers[mover].body.position;
    if (floor.crosses_closed(position, route, floor.closed_aisles_at(position)))
        return {};
    return route;
}
namespace {
std::vector<Vec2> unchecked_clearance_route(const FloorPlan &floor, const Mover &m, Vec2 target,
                                            std::span<const Body *const> obstacles, bool planning,
                                            RouteTies ties) {
    const auto &grid = floor.grid();
    if (grid.clear(m.body.position, target, m.body.half_extents, ties)) {
        const std::vector<Vec2> direct{target};
        if (std::none_of(obstacles.begin(), obstacles.end(), [&](const Body *other) {
                return swept_box_overlaps(m.body.position, target, m.body.half_extents + floor.clearance(),
                                          *other);
            }))
            return direct;
    }
    if (!planning)
        return {};
    const auto route = grid.path(m.body.position, target, m.body.half_extents, ties);
    if (route.empty())
        return {};
    return refine_route(floor, m, route, obstacles);
}
}
std::vector<Vec2> clearance_route(const FloorPlan &floor, const Mover &m, Vec2 target,
                                  std::span<const Body *const> obstacles, bool planning, RouteTies ties) {
    auto route = unchecked_clearance_route(floor, m, target, obstacles, planning, ties);
    if (floor.crosses_closed(m.body.position, route, floor.closed_aisles_at(m.body.position)))
        return {};
    return route;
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
void recover_route(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::size_t mover) {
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
    const auto inside = floor.closed_aisles_at(m.body.position);
    for (int id = 0; id < floor.grid().width() * floor.grid().height(); ++id)
        if (floor.closed_for(id, inside)) {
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
    const bool for_box = motion.settings.planning.detour_clearance;
    const float reach = motion.scaled(waypoint_reach_mm);
    const float radius =
        for_box ? reach : std::max(m.body.half_extents.x, m.body.half_extents.y) + 3 * floor.length_scale();
    if (for_box) {
        const Vec2 center = floor.dimension() / 2;
        const float gap = reach + floor.same_point();
        for (const Vec2 side : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}}) {
            Body edge;
            edge.shape = Shape::box;
            edge.motion = Motion::fixed;
            edge.position = center + Vec2{side.x * (center.x + 2 * gap), side.y * (center.y + 2 * gap)};
            edge.half_extents = {side.x == 0 ? center.x : gap, side.y == 0 ? center.y : gap};
            obstacles.push_back(edge);
        }
        for (auto &obstacle : obstacles)
            obstacle.half_extents = obstacle.half_extents + m.body.half_extents;
        if (motion.settings.planning.pressed_margin)
            for (auto &obstacle : obstacles) {
                const Vec2 offset = m.body.position - obstacle.position;
                const float room = std::max(std::abs(offset.x) - obstacle.half_extents.x,
                                            std::abs(offset.y) - obstacle.half_extents.y);
                if (room <= reach) {
                    const float excess = reach - room + motion.scaled(same_point_mm);
                    obstacle.half_extents = obstacle.half_extents - Vec2{excess, excess};
                }
            }
    }
    Navigation navigation(std::min(floor.cell_size().x, floor.cell_size().y) / 4, radius,
                          motion.settings.geometry.exact_predicates ? Predicates::exact
                                                                    : Predicates::filtered);
    navigation.rebuild({{0, 0}, floor.dimension()}, obstacles);
    auto route = navigation.path(m.body.position, m.destination);
    if (!route.empty() &&
        distance(route.back(), m.destination) < motion.same_point(route.back(), m.destination)) {
        m.route.follow(std::move(route));
        m.detour = true;
    }
    fleet.progress[mover].no_progress = 0;
    fleet.progress[mover].best_remaining = polyline_length(m.body.position, m.route.route());
}
}
