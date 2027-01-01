#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/reach.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <queue>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
void Goals::set(Mover &m, Vec2 target) {
    set(m, target, {});
}
void Goals::set(Mover &m, Vec2 target, std::vector<Vec2> route) {
    if (target != m.destination)
        m.stepped_aside = false;
    drive(m, target, std::move(route));
}
void Goals::bring_back(Mover &m, Vec2 target) {
    drive(m, target, {});
}
void Goals::drive(Mover &m, Vec2 target, std::vector<Vec2> route) {
    traffic.cancel_corridor_recovery(fleet, fleet.index(m), tick);
    passing.cancel(floor, fleet, motion, fleet.index(m), tick, log);
    if (m.goal_source == GoalKind::parking_staging || m.goal_source == GoalKind::making_way)
        m.goal_source = GoalKind::automatic;
    if (fleet.yields_to_cycle(fleet.index(m)))
        fleet.yields[fleet.index(m)].reset();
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
    bring_back(m, target);
    if (m.lifecycle == MoverLifecycle::unreachable)
        if (auto route = route_over_own_cell(m, target); !route.empty())
            drive(m, target, std::move(route));
}
bool Goals::reaches(const Mover &m, Vec2 target) const {
    if (!PlacesInReach(floor, m.body.position, m.body.half_extents).may_reach(target))
        return false;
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
    if (goes_round_corners(floor, m, motion, target))
        route.insert(route.begin(), center);
    else
        route = {target};
    return floor.crosses_closed(position, route, floor.closed_aisles_at(position)) ? std::vector<Vec2>{}
                                                                                   : route;
}
void Goals::redirect(std::size_t mover, std::vector<Vec2> route) {
    auto &m = fleet.movers[mover];
    const auto kind = m.goal_source;
    const auto before = fleet.progress;
    set(m, m.destination, std::move(route));
    m.goal_source = kind;
    for (std::size_t i = 0; i < before.size(); ++i) {
        fleet.progress[i].no_progress = before[i].no_progress;
        fleet.progress[i].route_recovery_attempts = before[i].route_recovery_attempts;
    }
}
std::vector<Vec2> Goals::onward_route(std::size_t mover) const {
    const auto &m = fleet.movers[mover];
    auto route = plan_route(floor, fleet, motion, mover, m.destination);
    if (route.empty())
        route.assign(m.route.route().begin(), m.route.route().end());
    return route;
}
void Goals::end_yield(std::size_t yielding) {
    auto &m = fleet.movers[yielding];
    if (fleet.yields_to_cycle(yielding) && fleet.yields[yielding]->cleared) {
        const auto kind = m.goal_source;
        set(m, m.destination, onward_route(yielding));
        m.goal_source = kind;
        return;
    }
    const float closest = fleet.progress[yielding].best_remaining;
    redirect(yielding, onward_route(yielding));
    fleet.progress[yielding].best_remaining = std::min(fleet.progress[yielding].best_remaining, closest);
}
Vec2 Goals::approach(const Mover &m, Vec2 target) const {
    const bool at_target = m.away_from(target) <= motion.scaled(waypoint_reach_mm);
    return target - (at_target ? m.parking : m.body.position);
}
PlaceOrder Goals::place_order(Vec2 travel) const {
    if (route_ties(motion.settings) != RouteTies::travel)
        return {};
    return {true, floor.same_point(), normalized(travel)};
}
bool PlaceOrder::prefers(Vec2 candidate, float score, Vec2 chosen, float chosen_score) const {
    if (!by_travel || std::abs(score - chosen_score) > same)
        return score < chosen_score;
    const Vec2 step = candidate - chosen;
    const float forward = dot(ahead, step);
    return forward < -same || (forward <= same && cross(ahead, step) > same);
}
namespace {
bool passes_parking(const Fleet &fleet, const Mover &mover, const PerTickSettings &motion) {
    return !fleet.left_goal(fleet.index(mover)) && !mover.operator_held && mover.moving() &&
           mover.goal_source != GoalKind::parking_staging &&
           (mover.goal_source == GoalKind::manual || distance(mover.destination, mover.parking) >=
                                                         motion.same_point(mover.destination, mover.parking));
}

bool crosses(const Mover &mover, const PerTickSettings &motion, const Body &parked) {
    return swept_path_overlaps(mover.body.position, mover.route.route(),
                               mover.body.half_extents + motion.clearance(), parked);
}

struct Driving {
    const Mover *mover;
    Aabb area;
};

std::vector<Driving> movers_past_parking(const Fleet &fleet, const PerTickSettings &motion) {
    std::vector<Driving> driving;
    for (const auto &mover : fleet.movers) {
        if (!passes_parking(fleet, mover, motion))
            continue;
        const Vec2 around = mover.body.half_extents + motion.clearance() * 2;
        Aabb area = swept_box_bounds(mover.body.position, mover.body.position, around);
        for (const Vec2 place : mover.route.route())
            area = area.merged(swept_box_bounds(place, place, around));
        driving.push_back({&mover, area});
    }
    return driving;
}

bool in_the_way(const std::vector<Driving> &driving, const PerTickSettings &motion, const Mover &m,
                Vec2 position) {
    Body parked = m.body;
    parked.position = position;
    const Aabb area = bounds(parked);
    return std::ranges::any_of(driving, [&](const Driving &other) {
        return other.mover != &m && other.area.overlaps(area) && crosses(*other.mover, motion, parked);
    });
}
}
Goals::Claims Goals::claimed_places() const {
    std::vector<Aabb> places;
    std::vector<std::size_t> owners;
    for (std::size_t owner = 0; owner < fleet.movers.size(); ++owner) {
        const auto &mover = fleet.movers[owner];
        const auto claim = [&](Vec2 place) {
            places.push_back({place, place});
            owners.push_back(owner);
        };
        claim(mover.body.position);
        claim(mover.moving() ? mover.destination : mover.body.position);
        if (const auto left = fleet.left_goal(owner))
            claim(*left);
    }
    SpatialGrid grid(std::max(floor.cell_size().x, floor.cell_size().y));
    grid.rebuild(places);
    return {std::move(grid), std::move(owners)};
}
Vec2 Goals::holding_position(const Mover &m, Vec2 target) const {
    const bool carrying = m.product.has_value();
    const auto &grid = floor.grid();
    const PlacesInReach in_reach(floor, m.body.position, m.body.half_extents);
    const auto has_way = [&](Vec2 place) {
        return !grid.path(m.body.position, place, m.body.half_extents, route_ties(motion.settings)).empty();
    };
    if (!(carrying && fleet.parks_enclosed(fleet.index(m))) && grid.cell(m.parking) != grid.cell(target) &&
        distance(m.parking, target) > length(m.body.half_extents) * 2 &&
        (!motion.settings.parking_traffic || !parking_conflict(m, m.parking)) &&
        in_reach.may_reach(m.parking) && has_way(m.parking))
        return m.parking;
    const float goal_clearance =
        carrying ? length(m.body.half_extents + fleet.max_half) + 2 * floor.mover_max_extent() : 0;
    const float spacing = motion.scaled(10);
    const auto apart_from = [&](Vec2 half_extents) {
        return length(m.body.half_extents + half_extents) + spacing;
    };
    const auto claims = claimed_places();
    const auto driving =
        motion.settings.parking_traffic ? movers_past_parking(fleet, motion) : std::vector<Driving>{};
    const float most_apart = apart_from(fleet.max_half) + floor.same_point();
    std::vector<std::size_t> near;
    const auto suits = [&](int cell) {
        const auto candidate = grid.center(cell);
        claims.places.query(swept_box_bounds(candidate, candidate, {most_apart, most_apart}), near);
        return std::ranges::none_of(near,
                                    [&](std::size_t claim) {
                                        const auto &other = fleet.movers[claims.owners[claim]];
                                        const Vec2 place = claims.places.bounds()[claim].min;
                                        return &other != &m && distance(candidate, place) <
                                                                   apart_from(other.body.half_extents);
                                    }) &&
               !in_the_way(driving, motion, m, candidate) && has_way(candidate);
    };
    struct Place {
        float score;
        int cell;
        bool operator>(const Place &other) const {
            return std::tie(score, cell) > std::tie(other.score, other.cell);
        }
    };
    std::vector<Place> places;
    for (int id = 0; id < grid.width() * grid.height(); ++id) {
        if (grid.blocked(id) || floor.processing_cell(id) || floor.passage_cell(id) ||
            (plans_drive(motion.settings) && floor.behind_stations(id)) || !in_reach.may_reach_center(id))
            continue;
        const float apart = distance(grid.center(id), target);
        if (apart >= goal_clearance)
            places.push_back(
                {apart + grid.weight(id) * std::max(floor.cell_size().x, floor.cell_size().y), id});
    }
    const auto order = place_order(approach(m, target));
    if (!order.by_travel) {
        std::priority_queue nearest(std::greater<Place>{}, std::move(places));
        while (!nearest.empty()) {
            if (suits(nearest.top().cell))
                return grid.center(nearest.top().cell);
            nearest.pop();
        }
        return m.parking;
    }
    float best = std::numeric_limits<float>::infinity();
    Vec2 result = m.parking;
    for (const auto &[score, cell] : places)
        if (order.prefers(grid.center(cell), score, result, best) && suits(cell)) {
            best = std::min(best, score);
            result = grid.center(cell);
        }
    return result;
}
bool Goals::parking_conflict(const Mover &m, Vec2 position) const {
    Body parked = m.body;
    parked.position = position;
    return std::ranges::any_of(fleet.movers, [&](const Mover &other) {
        return &other != &m && passes_parking(fleet, other, motion) && crosses(other, motion, parked);
    });
}
void Goals::coordinate_parking() {
    if (!motion.settings.parking_traffic)
        return;
    std::optional<std::vector<Driving>> driving;
    const auto conflict = [&](const Mover &m) {
        if (!driving)
            driving = movers_past_parking(fleet, motion);
        return in_the_way(*driving, motion, m, m.parking);
    };
    for (auto &m : fleet.movers) {
        const bool staging = m.goal_source == GoalKind::parking_staging;
        if (m.operator_held || m.goal_source == GoalKind::manual || m.goal_source == GoalKind::making_way ||
            (!staging && (!m.moving() ||
                          distance(m.destination, m.parking) >= motion.same_point(m.destination, m.parking))))
            continue;
        if (!conflict(m)) {
            if (staging) {
                bring_back(m, m.parking);
                driving.reset();
            }
            continue;
        }
        if (staging)
            continue;
        const auto staging_place = holding_position(m, m.parking);
        if (distance(staging_place, m.parking) > motion.same_point(staging_place, m.parking)) {
            set(m, staging_place);
            m.goal_source = GoalKind::parking_staging;
            driving.reset();
        }
    }
}
}
