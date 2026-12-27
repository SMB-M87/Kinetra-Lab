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
constexpr float corner_margin_mm = 3;
constexpr std::size_t refine_node_budget = 256;
constexpr float near_route_cells = 1.01f;

std::vector<Vec2> refine_route(const FloorPlan &floor, const Mover &m, std::span<const Vec2> route,
                               std::span<const Body *const> obstacles) {
    const BoxRouteOptions options{.half_extents = m.body.half_extents,
                                  .clearance = floor.clearance(),
                                  .corner_margin =
                                      Vec2{corner_margin_mm, corner_margin_mm} * floor.length_scale(),
                                  .max_nodes = refine_node_budget};
    const Vec2 position = m.body.position;
    const float reach = near_route_cells * std::max(floor.cell_size().x, floor.cell_size().y);
    std::vector<const Body *> near, far;
    for (const auto *other : obstacles) {
        const float around =
            length(options.half_extents + other->half_extents + options.corner_margin) + reach;
        bool close = false;
        Vec2 from = position;
        for (const Vec2 to : route) {
            close = close || distance_to_segment(other->position, from, to) < around;
            from = to;
        }
        (close ? near : far).push_back(other);
    }
    auto refined = route_around_boxes(floor.grid(), position, route, near, options);
    const bool within_budget = route.size() + 2 + 4 * near.size() <= options.max_nodes;
    const bool holds = refined.empty() ? within_budget : std::ranges::none_of(far, [&](const Body *other) {
        return swept_path_overlaps(position, refined, options.half_extents + options.clearance, *other);
    });
    return holds ? refined : route_around_boxes(floor.grid(), position, route, obstacles, options);
}

bool obstructs(const Fleet &fleet, const PerTickSettings &motion, std::size_t mover) {
    const auto &m = fleet.movers[mover];
    return !m.moving() || m.operator_held || fleet.progress[mover].no_progress >= motion.obstruction;
}

std::vector<Vec2> grid_route(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion,
                             std::size_t mover, Vec2 target, bool require_departure) {
    const auto &m = fleet.movers[mover];
    if (require_departure && place_taken(floor, fleet, motion, target, m.body.half_extents, mover))
        return {};
    auto route = floor.grid().path(m.body.position, target, m.body.half_extents, route_ties(motion.settings));
    if (route.empty() ||
        (!require_departure && distance(target, m.parking) > motion.same_point(target, m.parking) &&
         fleet.progress[mover].no_progress < motion.obstruction))
        return route;
    std::vector<const Body *> obstacles;
    for (std::size_t j = 0; j < fleet.movers.size(); ++j)
        if (j != mover && obstructs(fleet, motion, j))
            obstacles.push_back(&fleet.movers[j].body);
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
bool place_taken(const FloorPlan &floor, const Fleet &fleet, const PerTickSettings &motion, Vec2 place,
                 Vec2 half_extents, std::optional<std::size_t> mover) {
    for (std::size_t j = 0; j < fleet.movers.size(); ++j)
        if (j != mover && obstructs(fleet, motion, j) &&
            swept_box_overlaps(place, place, half_extents + floor.clearance(), fleet.movers[j].body))
            return true;
    return false;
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
std::vector<int> open_cells_around(const WeightedGrid &grid, Vec2 point, float rounding, int beyond) {
    const Vec2 slack{rounding, rounding};
    const int low = grid.cell(point - slack), high = grid.cell(point + slack), width = grid.width();
    std::vector<int> cells;
    if (low < 0 || high < 0)
        return cells;
    const int bottom = std::min(high / width + beyond, grid.height() - 1);
    const int right = std::min(high % width + beyond, width - 1);
    for (int row = std::max(low / width - beyond, 0); row <= bottom; ++row)
        for (int column = std::max(low % width - beyond, 0); column <= right; ++column)
            if (const int cell = row * width + column; !grid.blocked(cell))
                cells.push_back(cell);
    return cells;
}
}
std::vector<bool> stops_in_reach(const FloorPlan &floor, const Mover &m, const PerTickSettings &motion,
                                 std::span<const Vec2> stops) {
    const auto &grid = floor.grid();
    const auto ties = route_ties(motion.settings);
    const bool edges_open = ties == RouteTies::travel, straight = !motion.settings.path_planning;
    const float rounding = edges_open ? floor.same_point() : 0;
    const Vec2 position = m.body.position, extent = m.body.half_extents;
    const auto inside = floor.closed_aisles_at(position);
    const auto open = [&](int cell) { return straight || !floor.closed_for(cell, inside); };
    const auto clear = [&](Vec2 from, Vec2 to) { return grid.clear(from, to, extent, ties); };

    std::vector<bool> entered(std::size_t(grid.width()) * std::size_t(grid.height()));
    const auto search_from = [&](Vec2 start) {
        static_cast<void>(grid.search(
            start,
            [&entered](int cell) {
                entered[std::size_t(cell)] = true;
                return false;
            },
            open, extent));
    };
    const auto under = open_cells_around(grid, position, rounding, 0);
    const auto beside = open_cells_around(grid, position, rounding, 1);
    if (!edges_open)
        search_from(position);
    else if (!under.empty() && clear(position, position)) {
        for (const int cell : beside)
            if (!entered[std::size_t(cell)] && open(cell) && under != std::vector{cell} &&
                clear(position, grid.center(cell)))
                search_from(grid.center(cell));
        entered[std::size_t(grid.cell(position))] = true;
    }

    const auto arrives = [&](Vec2 stop) {
        const int own = grid.cell(stop);
        if (own < 0 || !open(own) || (straight && floor.crosses_closed(position, {&stop, 1}, inside)))
            return false;
        const auto around = open_cells_around(grid, stop, rounding, 1);
        const auto touched = open_cells_around(grid, stop, rounding, 0);
        return (std::ranges::find_first_of(beside, touched) != beside.end() && clear(position, stop)) ||
               std::ranges::any_of(around, [&](int cell) {
                   return entered[std::size_t(cell)] && clear(grid.center(cell), stop);
               });
    };
    std::vector<bool> result;
    for (const Vec2 stop : stops)
        result.push_back(arrives(stop));
    return result;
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
