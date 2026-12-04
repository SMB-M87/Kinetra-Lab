#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <limits>

namespace i4sim::detail {
using namespace kinetra;
void Goals::set(Mover &m, Vec2 target) {
    set(m, target, {});
}
void Goals::set(Mover &m, Vec2 target, std::vector<Vec2> route) {
    traffic.cancel_corridor_recovery(fleet, fleet.index(m), tick);
    passing.cancel(floor, fleet, motion, fleet.index(m), tick, log);
    // A manual goal stays manual until arrival; a parking staging goal is replaced.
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
Vec2 Goals::holding_position(const Mover &m, Vec2 target) const {
    // Each mover retains its own blueprint parking reservation. Prefer that
    // known safe waiting area over filling a narrow factory aisle with queues.
    // A mover with a product does not wait at an enclosed parking place: the neighbors that
    // park around it meanwhile close it in, and when its turn comes it cannot leave, while
    // the product it carries holds a place in the producer queue (MAS-demonstrator).
    const bool carrying = m.product.has_value();
    if (!(carrying && fleet.parks_enclosed(fleet.index(m))) &&
        floor.grid().cell(m.parking) != floor.grid().cell(target) &&
        distance(m.parking, target) > length(m.body.half_extents) * 2 &&
        (!motion.settings.parking_traffic || !parking_conflict(m, m.parking)) &&
        !floor.grid().path(m.body.position, m.parking, m.body.half_extents).empty())
        return m.parking;
    // A mover with a product waits for a producer, `target`: clear of its processing goal by
    // two mover lengths beyond touching, so that the mover whose turn it is can drive in.
    const float goal_clearance =
        carrying ? length(m.body.half_extents + fleet.max_half) + 2 * floor.mover_max_extent() : 0;
    // How far beyond touching a holding place keeps from every other mover and its goal.
    const float spacing = motion.scaled(10);
    float best = std::numeric_limits<float>::infinity();
    Vec2 result = m.parking;
    for (int id = 0; id < floor.grid().width() * floor.grid().height(); ++id) {
        if (floor.grid().blocked(id))
            continue;
        const auto candidate = floor.grid().center(id);
        // A passage one cell wide is no place to wait in: it closes the way through
        // (NumericsSettings::holding_avoids_passages).
        bool available = !floor.processing_cell(id) && distance(candidate, target) >= goal_clearance &&
                         !(motion.settings.numerics.holding_avoids_passages && floor.passage_cell(id));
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
        if (score < best && !floor.grid().path(m.body.position, candidate, m.body.half_extents).empty()) {
            best = score;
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
        // Reuse footprint-aware staging selection, excluding protected routes.
        // If no staging place is reachable, retain the existing goal and let
        // local avoidance stop safely; retry the interlock on the next tick.
        const auto staging_place = holding_position(m, m.parking);
        if (distance(staging_place, m.parking) > motion.same_point(staging_place, m.parking)) {
            set(m, staging_place);
            m.goal_source = GoalKind::parking_staging;
        }
    }
}
} // namespace i4sim::detail
