#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/routing.h"

#include <kinetra/simulation/box_route.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float neighbour_gap_mm = 20;
constexpr float neighbour_cost = 3;

bool stands(const Mover &mover) {
    return !mover.moving() || mover.operator_held;
}

bool leaves_parking(const Mover &mover, const PerTickSettings &motion) {
    return !heads_for_parking(mover, motion) && mover.goal_source != GoalKind::making_way &&
           mover.goal_source != GoalKind::parking_staging;
}

std::vector<Body> standing(const Fleet &fleet, std::size_t mover) {
    std::vector<Body> bodies;
    for (std::size_t other = 0; other < fleet.movers.size(); ++other)
        if (other != mover && stands(fleet.movers[other]))
            bodies.push_back(fleet.movers[other].body);
    return bodies;
}

std::vector<Body> parked_soon(const Fleet &fleet, const PerTickSettings &motion, std::size_t mover,
                              std::optional<std::size_t> neighbour = {}) {
    std::vector<Body> bodies;
    for (std::size_t other = 0; other < fleet.movers.size(); ++other) {
        const auto &m = fleet.movers[other];
        if (other == mover || other == neighbour)
            continue;
        if (stands(m))
            bodies.push_back(m.body);
        if (leaves_parking(m, motion) || (stands(m) && m.away_from(m.parking) == 0))
            continue;
        bodies.push_back(m.body);
        bodies.back().position = m.parking;
    }
    return bodies;
}

bool on_left_goal(const Goals &goals, const Body &body, Vec2 place) {
    const auto &fleet = goals.fleet;
    for (std::size_t mover = 0; mover < fleet.movers.size(); ++mover)
        if (const auto left = fleet.left_goal(mover)) {
            auto returned = fleet.movers[mover].body;
            returned.position = *left;
            if (swept_box_overlaps(place, place, body.half_extents + goals.motion.clearance(), returned))
                return true;
        }
    return false;
}

std::vector<Vec2> way_to(const Goals &goals, const Mover &mover, Vec2 place,
                         const std::vector<Body> &bodies) {
    std::vector<const Body *> obstacles;
    for (const auto &body : bodies)
        obstacles.push_back(&body);
    return clearance_route(goals.floor, mover, place, obstacles,
                           goes_round_corners(goals.floor, mover, goals.motion, place),
                           route_ties(goals.motion.settings));
}

float drive_to_work(Vec2 place, std::span<const Vec2> next_work) {
    float drive = 0;
    for (const Vec2 station : next_work)
        drive += distance(place, station) / float(next_work.size());
    return drive;
}

void exchange_parking(Fleet &fleet, std::size_t a, std::size_t b) {
    std::swap(fleet.movers[a].parking, fleet.movers[b].parking);
    std::vector<bool>::swap(fleet.enclosed[a], fleet.enclosed[b]);
}

std::optional<std::size_t> who_moves_up(const Goals &goals, std::size_t mover, const Shuttle &shuttle) {
    const auto &fleet = goals.fleet;
    const auto &m = fleet.movers[mover];
    std::optional<std::size_t> nearest;
    float least = std::numeric_limits<float>::infinity();
    for (std::size_t index = 0; index < fleet.movers.size(); ++index) {
        const auto &parked = fleet.movers[index];
        if (index == mover || shuttle.contains(index) || parked.moving() || parked.operator_held ||
            parked.product || parked.goal_source != GoalKind::automatic ||
            parked.body.half_extents != m.body.half_extents || !heads_for_parking(parked, goals.motion) ||
            distance(parked.body.position, m.parking) >= least)
            continue;
        const auto others = parked_soon(fleet, goals.motion, mover, index);
        const auto up = way_to(goals, parked, m.parking, others);
        const float drive = polyline_length(parked.body.position, up);
        if (up.empty() || drive >= least || way_to(goals, m, parked.parking, others).empty())
            continue;
        nearest = index;
        least = drive;
    }
    return nearest;
}
}

Vec2 start_place(const Mover &mover) {
    return mover.definition.position + mover.body.half_extents;
}

bool heads_for_parking(const Mover &mover, const PerTickSettings &motion) {
    return distance(mover.destination, mover.parking) <= motion.same_point(mover.destination, mover.parking);
}

void take_parking(Goals &goals, std::size_t mover, std::span<const Vec2> next_work) {
    auto &fleet = goals.fleet;
    const auto &m = fleet.movers[mover];
    const auto bodies = parked_soon(fleet, goals.motion, mover);
    const float gap = goals.motion.scaled(neighbour_gap_mm);
    struct Candidate {
        bool enclosed;
        float least, after;
        std::size_t owner;
    };
    std::vector<Candidate> candidates;
    for (std::size_t owner = 0; owner < fleet.movers.size(); ++owner) {
        const auto &other = fleet.movers[owner];
        const bool enclosed = fleet.parks_enclosed(owner);
        if (other.body.half_extents != m.body.half_extents || (enclosed && m.product) ||
            (owner != mover &&
             (!leaves_parking(other, goals.motion) || on_left_goal(goals, m.body, other.parking))))
            continue;
        const auto neighbours = std::ranges::count_if(bodies, [&](const Body &body) {
            return swept_box_overlaps(other.parking, other.parking, m.body.half_extents + Vec2{gap, gap},
                                      body);
        });
        const float after = drive_to_work(other.parking, next_work) +
                            neighbour_cost * float(neighbours) * goals.floor.mover_max_extent();
        candidates.push_back({enclosed, distance(m.body.position, other.parking) + after, after, owner});
    }
    std::ranges::sort(candidates, {},
                      [](const Candidate &c) { return std::tie(c.enclosed, c.least, c.owner); });
    const Candidate *best = nullptr;
    float cost = std::numeric_limits<float>::infinity();
    for (const auto &candidate : candidates) {
        if (best && (candidate.enclosed != best->enclosed || candidate.least >= cost))
            break;
        const auto way = way_to(goals, m, fleet.movers[candidate.owner].parking, bodies);
        if (const float whole = polyline_length(m.body.position, way) + candidate.after;
            !way.empty() && whole < cost) {
            best = &candidate;
            cost = whole;
        }
    }
    if (!best || best->owner == mover)
        return;
    exchange_parking(fleet, mover, best->owner);
}

Vec2 waiting_place(Goals &goals, std::size_t mover, Vec2 target) {
    const auto &m = goals.fleet.movers[mover];
    if (goals.motion.settings.planning.demand_parking && m.product)
        take_parking(goals, mover, {&target, 1});
    return goals.holding_position(m, target);
}

void leave_shut_parking(Goals &goals, const Production &production, const Shuttle &shuttle) {
    auto &fleet = goals.fleet;
    for (std::size_t index = 0; index < fleet.movers.size(); ++index) {
        auto &m = fleet.movers[index];
        const bool cut_off = m.lifecycle == MoverLifecycle::unreachable;
        if ((goals.tick + index) % goals.motion.replan != 0 || shuttle.contains(index) || m.operator_held ||
            (!cut_off && (m.product || !m.moving())) || m.goal_source != GoalKind::automatic ||
            !heads_for_parking(m, goals.motion))
            continue;
        if (auto way = way_to(goals, m, m.parking, standing(fleet, index)); !way.empty()) {
            if (cut_off)
                goals.set(m, m.parking, std::move(way));
            continue;
        }
        const Vec2 shut = m.parking;
        take_parking(goals, index, m.product ? std::vector<Vec2>{} : production.first_stops(goals.floor));
        if (const auto neighbour =
                m.parking == shut && !m.product ? who_moves_up(goals, index, shuttle) : std::nullopt) {
            exchange_parking(fleet, index, *neighbour);
            goals.set(fleet.movers[*neighbour], shut);
        }
        if (m.parking != shut)
            goals.set(m, m.parking);
    }
}

bool hand_over_parking(Fleet &fleet, std::span<const Vec2> places) {
    const auto count = fleet.movers.size();
    std::vector<bool> given(count), enclosed(count);
    for (std::size_t mover = 0; mover < count; ++mover) {
        std::size_t owner = 0;
        while (owner < count &&
               (given[owner] || fleet.movers[owner].parking != places[mover] ||
                fleet.movers[owner].body.half_extents != fleet.movers[mover].body.half_extents))
            ++owner;
        if (owner == count)
            return false;
        given[owner] = true;
        enclosed[mover] = fleet.enclosed[owner];
    }
    for (std::size_t mover = 0; mover < count; ++mover)
        fleet.movers[mover].parking = places[mover];
    fleet.enclosed = std::move(enclosed);
    return true;
}

void return_to_start_places(Goals &goals) {
    auto &movers = goals.fleet.movers;
    std::vector<Vec2> places;
    std::vector<std::size_t> homeward;
    for (std::size_t index = 0; index < movers.size(); ++index) {
        const auto &m = movers[index];
        places.push_back(start_place(m));
        if (m.parking != places.back() && m.goal_source != GoalKind::making_way &&
            !leaves_parking(m, goals.motion))
            homeward.push_back(index);
    }
    hand_over_parking(goals.fleet, places);
    for (const std::size_t index : homeward)
        goals.set(movers[index], movers[index].parking);
}

std::vector<Vec2> parking_after_change(const Fleet &fleet, std::span<const std::optional<Vec2>> kept) {
    const auto count = fleet.movers.size();
    std::vector<std::optional<Vec2>> places(count);
    std::vector<bool> given(count);
    const auto same_size = [&](std::size_t a, std::size_t b) {
        return fleet.movers[a].body.half_extents == fleet.movers[b].body.half_extents;
    };
    const auto give = [&](std::size_t mover, std::size_t owner) {
        places[mover] = fleet.movers[owner].parking;
        given[owner] = true;
    };
    for (std::size_t mover = 0; mover < count; ++mover)
        if (!kept[mover])
            give(mover, mover);
    for (std::size_t mover = 0; mover < count; ++mover)
        for (std::size_t owner = 0; owner < count && !places[mover]; ++owner)
            if (!given[owner] && same_size(mover, owner) && fleet.movers[owner].parking == *kept[mover])
                give(mover, owner);
    for (std::size_t mover = 0; mover < count; ++mover) {
        if (places[mover])
            continue;
        std::optional<std::size_t> nearest;
        const auto far = [&](std::size_t owner) {
            return distance(fleet.movers[mover].body.position, fleet.movers[owner].parking);
        };
        for (std::size_t owner = 0; owner < count; ++owner)
            if (!given[owner] && same_size(mover, owner) && (!nearest || far(owner) < far(*nearest)))
                nearest = owner;
        give(mover, *nearest);
    }
    std::vector<Vec2> result;
    for (const auto &place : places)
        result.push_back(*place);
    return result;
}
}
