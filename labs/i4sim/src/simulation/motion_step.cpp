#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <span>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
bool cuts_a_corner(const Goals &goals, std::size_t mover, std::span<const Vec2> route) {
    const auto &movers = goals.fleet.movers;
    const auto &m = movers[mover];
    const Vec2 extent = m.body.half_extents + goals.motion.clearance();
    return std::ranges::any_of(movers, [&](const Mover &other) {
        return &other != &m && length(other.body.velocity) < goals.motion.stop_speed &&
               swept_box_overlaps(m.body.position, route[1], extent, other.body) &&
               !swept_box_overlaps(route[0], route[1], extent, other.body);
    });
}

bool follow_route(Goals &goals, std::size_t i) {
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    if (m.operator_held || !m.moving())
        return false;
    const bool temporary = m.goal_source == GoalKind::making_way;
    const bool yielding = goals.fleet.yields_to_cycle(i);
    if (!temporary && !yielding && !m.detour && ++tracking.replan >= goals.motion.replan &&
        tracking.no_progress >= goals.motion.obstruction) {
        auto route = plan_route(goals.floor, goals.fleet, goals.motion, i, m.destination);
        if (!route.empty()) {
            m.route.follow(std::move(route));
            tracking.best_remaining = polyline_length(m.body.position, m.route.route());
        }
        tracking.replan = 0;
        ++goals.fleet.timers.replans;
    }
    if (m.route.route().empty()) {
        goals.set(m, m.destination);
        if (m.lifecycle == MoverLifecycle::unreachable)
            return false;
    }
    if (++tracking.no_progress >=
            goals.motion.stall + std::min(route_recovery_backoff_limit, tracking.route_recovery_attempts) *
                                     goals.motion.route_recovery_backoff &&
        goals.motion.settings.route_recovery && !temporary && !yielding) {
        recover_route(goals.floor, goals.fleet, goals.motion, i);
        ++tracking.route_recovery_attempts;
        ++goals.fleet.timers.route_recoveries;
    }
    if (finite(m.body.position))
        m.route.advance(
            m.body.position, 1,
            PassWithinReach{goals.floor.grid(), m.body.half_extents, goals.motion.scaled(waypoint_reach_mm),
                            route_ties(goals.motion.settings), [&](std::span<const Vec2> route) {
                                const auto remaining = route.subspan(1);
                                const auto &floor = goals.floor;
                                if (goals.motion.settings.planning.detour_clearance &&
                                    cuts_a_corner(goals, i, route))
                                    return false;
                                if (floor.any_closed() &&
                                    floor.crosses_closed(m.body.position, remaining.first(1),
                                                         floor.closed_aisles_at(m.body.position)))
                                    return false;
                                return !temporary || MakeWay::shortcut_clear(goals, m, remaining);
                            }});
    return true;
}

template <std::size_t First, std::size_t Last> void run_steps(MoverPipeline &steps, MoverStep &step) {
    if constexpr (First < Last) {
        if (steps.enabled(First))
            steps.system<First>().run(step);
        run_steps<First + 1, Last>(steps, step);
    }
}
}

void PrepareRoutes::run(MotionTick &tick) const {
    auto &goals = tick.goals;
    const auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    tick.routes_prepared = (motion.settings.junction_traffic && goals.floor.junction_count() > 0) ||
                           (motion.settings.corridor_traffic && goals.floor.corridor_count() > 0) ||
                           (PredictivePassing::enabled(motion.settings) && fleet.movers.size() > 1);
    if (tick.routes_prepared)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            follow_route(goals, i);
}

void CoordinateTraffic::run(MotionTick &tick) const {
    auto &goals = tick.goals;
    auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    Traffic::begin_tick(fleet);
    if (tick.right_of_way)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            fleet.movers[i].coordination.right_of_way = tick.right_of_way->granted(i);
    if (motion.settings.corridor_traffic)
        goals.traffic.recover_corridors(goals.floor, fleet, goals.tick, *tick.index);
    MakeWay::steer_yields(goals.floor, fleet, motion);
    goals.passing.coordinate(goals.floor, fleet, motion, goals.tick, goals.log);
    goals.traffic.admit(goals.floor, fleet, motion, *tick.index, tick.boxes);
}

void MoveMovers::run(MotionTick &tick) {
    auto &goals = tick.goals;
    auto &fleet = goals.fleet;
    NeighborQuery &neighbors = steps_.system<mover_step::neighbors>();
    MoverSteering &steering = steps_.system<mover_step::steering>();
    neighbors.begin_tick(fleet.movers.size());
    steering.begin_tick(fleet.movers.size(), goals.motion);
    const bool phases = safety_stop_on(goals.motion.settings) && steps_.enabled(mover_step::safety_stop);
    moving_.steps.clear();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        auto &m = fleet.movers[i];
        if (!m.product)
            ++m.idle_ticks;
        if (m.operator_held || !m.moving())
            continue;
        if (!tick.routes_prepared && !follow_route(goals, i))
            continue;
        MoverStep step{tick, i};
        if (!phases) {
            steps_.run(step);
            continue;
        }
        run_steps<0, mover_step::safety_stop>(steps_, step);
        moving_.steps.push_back(step);
    }
    if (!phases)
        return;
    steps_.system<mover_step::safety_stop>().plan(tick, moving_.steps);
    for (auto &step : moving_.steps)
        run_steps<mover_step::safety_stop, mover_step::progress>(steps_, step);
    for (auto &step : moving_.steps)
        run_steps<mover_step::progress, MoverPipeline::size>(steps_, step);
}
}
