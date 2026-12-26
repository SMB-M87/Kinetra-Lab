#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
void Goals::set(Mover &m, Vec2 target) {
    set(m, target, {});
}
void Goals::set(Mover &m, Vec2 target, std::vector<Vec2> route) {
    traffic.cancel_corridor_recovery(fleet, fleet.index(m), tick);
    passing.cancel(floor, fleet, motion, fleet.index(m), tick, log);
    if (m.goal_source == GoalKind::parking_staging || m.goal_source == GoalKind::making_way)
        m.goal_source = GoalKind::automatic;
    m.destination = target;
    m.route.follow(route.empty() ? plan_route(floor, fleet, motion, fleet.index(m), target)
                                 : std::move(route));
    m.lifecycle = m.route.following() ? MoverLifecycle::moving : MoverLifecycle::unreachable;
    auto &tracking = fleet.progress[fleet.index(m)];
    tracking.replan = tracking.no_progress = 0;
    tracking.best_remaining = polyline_length(m.body.position, m.route.route());
    m.detour = false;
    tracking.route_recovery_attempts = 0;
    tracking.make_way_braking = false;
}
void Goals::resume(Mover &m, Vec2 target) {
    set(m, target);
    if (m.lifecycle == MoverLifecycle::unreachable)
        if (auto route = route_over_own_cell(m, target); !route.empty())
            set(m, target, std::move(route));
}
bool Goals::reaches(const Mover &m, Vec2 target) const {
    return !plan_route(floor, fleet, motion, fleet.index(m), target).empty() ||
           !route_over_own_cell(m, target).empty();
}
std::vector<Vec2> Goals::route_over_own_cell(const Mover &m, Vec2 target) const {
    const auto &grid = floor.grid();
    const auto ties = route_ties(motion.settings);
    const Vec2 position = m.body.position, extent = m.body.half_extents;
    const Vec2 center = grid.center(grid.cell(position));
    auto route = grid.path(center, target, extent, ties);
    if (route.empty() || !grid.clear(position, center, extent, ties))
        return {};
    if (motion.settings.path_planning)
        route.insert(route.begin(), center);
    else
        route = {target};
    return floor.crosses_closed(position, route, floor.closed_aisles_at(position)) ? std::vector<Vec2>{}
                                                                                   : route;
}
Vec2 Goals::approach(const Mover &m, Vec2 target) const {
    const bool at_target = distance(m.body.position, target) <= motion.scaled(waypoint_reach_mm);
    return target - (at_target ? m.parking : m.body.position);
}
Vec2 Goals::holding_position(const Mover &m, Vec2 target) const {
    const bool carrying = m.product.has_value();
    if (!(carrying && fleet.parks_enclosed(fleet.index(m))) &&
        floor.grid().cell(m.parking) != floor.grid().cell(target) &&
        distance(m.parking, target) > length(m.body.half_extents) * 2 &&
        (!motion.settings.parking_traffic || !parking_conflict(m, m.parking)) &&
        !floor.grid()
             .path(m.body.position, m.parking, m.body.half_extents, route_ties(motion.settings))
             .empty())
        return m.parking;
    const float goal_clearance =
        carrying ? length(m.body.half_extents + fleet.max_half) + 2 * floor.mover_max_extent() : 0;
    const float spacing = motion.scaled(10);
    float best = std::numeric_limits<float>::infinity();
    Vec2 result = m.parking;
    const bool by_travel = route_ties(motion.settings) == RouteTies::travel;
    const float same = by_travel ? floor.same_point() : 0;
    const Vec2 ahead = by_travel ? normalized(approach(m, target)) : Vec2{};
    const auto preferred = [&](Vec2 candidate, float score) {
        if (!by_travel || std::abs(score - best) > same)
            return score < best;
        const Vec2 step = candidate - result;
        const float forward = dot(ahead, step);
        return forward < -same || (forward <= same && cross(ahead, step) > same);
    };
    for (int id = 0; id < floor.grid().width() * floor.grid().height(); ++id) {
        if (floor.grid().blocked(id))
            continue;
        const auto candidate = floor.grid().center(id);
        bool available = !floor.processing_cell(id) && distance(candidate, target) >= goal_clearance &&
                         !floor.passage_cell(id);
        for (const auto &other : fleet.movers)
            if (&other != &m &&
                (distance(candidate, other.body.position) <
                     length(m.body.half_extents + other.body.half_extents) + spacing ||
                 (other.moving() && distance(candidate, other.destination) <
                                        length(m.body.half_extents + other.body.half_extents) + spacing)))
                available = false;
        if (!available || (motion.settings.parking_traffic && parking_conflict(m, candidate)))
            continue;
        const float score = distance(candidate, target) +
                            floor.grid().weight(id) * std::max(floor.cell_size().x, floor.cell_size().y);
        if (preferred(candidate, score) &&
            !floor.grid()
                 .path(m.body.position, candidate, m.body.half_extents, route_ties(motion.settings))
                 .empty()) {
            best = std::min(best, score);
            result = candidate;
        }
    }
    return result;
}
bool Goals::parking_conflict(const Mover &m, Vec2 position) const {
    Body parked = m.body;
    parked.position = position;
    for (const auto &other : fleet.movers) {
        if (&other == &m || other.operator_held || !other.moving() ||
            other.goal_source == GoalKind::parking_staging ||
            (other.goal_source != GoalKind::manual &&
             distance(other.destination, other.parking) <
                 motion.same_point(other.destination, other.parking)))
            continue;
        if (swept_path_overlaps(other.body.position, other.route.route(),
                                other.body.half_extents + motion.clearance(), parked))
            return true;
    }
    return false;
}
void Goals::coordinate_parking() {
    if (!motion.settings.parking_traffic)
        return;
    for (auto &m : fleet.movers) {
        const bool staging = m.goal_source == GoalKind::parking_staging;
        if (m.operator_held || m.goal_source == GoalKind::manual || m.goal_source == GoalKind::making_way ||
            (!staging && (!m.moving() ||
                          distance(m.destination, m.parking) >= motion.same_point(m.destination, m.parking))))
            continue;
        if (!parking_conflict(m, m.parking)) {
            if (staging)
                set(m, m.parking);
            continue;
        }
        if (staging)
            continue;
        const auto staging_place = holding_position(m, m.parking);
        if (distance(staging_place, m.parking) > motion.same_point(staging_place, m.parking)) {
            set(m, staging_place);
            m.goal_source = GoalKind::parking_staging;
        }
    }
}
}
