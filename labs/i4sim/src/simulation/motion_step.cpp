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
/// Brings mover `i`'s route up to date for this tick: replans it after sustained lack of
/// progress, plans one when it has none, recovers it from a stall and drops the waypoints
/// the mover has reached. Returns whether the mover moves in this tick: not when it is held,
/// stands, or found no route.
bool follow_route(Goals &goals, std::size_t i) {
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    if (m.operator_held || !m.moving())
        return false;
    // Congestion includes this mover's footprint; it is not evidence that
    // its route is obstructed. Replan only after sustained lack of progress.
    const bool temporary = m.goal_source == GoalKind::making_way;
    if (!temporary && !m.detour && ++tracking.replan >= goals.motion.replan &&
        tracking.no_progress >= goals.motion.obstruction) {
        auto route = plan_route(goals.floor, goals.fleet, goals.motion, i, m.destination);
        if (!route.empty()) {
            m.route.follow(std::move(route));
            tracking.best_remaining = polyline_length(m.body.position, m.route.route());
        }
        tracking.replan = 0;
    }
    if (m.route.route().empty()) {
        goals.set(m, m.destination);
        if (m.lifecycle == MoverLifecycle::unreachable)
            return false;
    }
    if (++tracking.no_progress >=
            goals.motion.stall + std::min(route_recovery_backoff_limit, tracking.route_recovery_attempts) *
                                     goals.motion.route_recovery_backoff &&
        goals.motion.settings.route_recovery && !temporary) {
        recover_route(goals.floor, goals.fleet, goals.motion, i);
        ++tracking.route_recovery_attempts;
    }
    // A mover on a temporary trip passes a waypoint only where the shorter way stays clear.
    // At a position that is not finite no waypoint is within reach, and advance() would throw.
    if (finite(m.body.position))
        m.route.advance(m.body.position, 1,
                        PassWithinReach{goals.floor.grid(), m.body.half_extents,
                                        goals.motion.scaled(waypoint_reach_mm),
                                        [&](std::span<const Vec2> remaining) {
                                            return !temporary || MakeWay::shortcut_clear(goals, m, remaining);
                                        }});
    return true;
}

/// Runs the steps `First` up to but not including `Last` of `steps` that are on, in order, on
/// `step`: one phase of a mover's move.
template <std::size_t First, std::size_t Last> void run_steps(MoverPipeline &steps, MoverStep &step) {
    if constexpr (First < Last) {
        if (steps.enabled(First))
            steps.system<First>().run(step);
        run_steps<First + 1, Last>(steps, step);
    }
}
} // namespace

void PrepareRoutes::run(MotionTick &tick) const {
    auto &goals = tick.goals;
    const auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    // With coordination on, every route is prepared before coordination reads them.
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
    // Corridor recovery and passing claim movers first; admission then skips their zones.
    Traffic::begin_tick(fleet);
    // begin_tick() cleared every mover's flag, which only a grant sets again.
    if (tick.right_of_way)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            fleet.movers[i].coordination.right_of_way = tick.right_of_way->granted(i);
    if (motion.settings.corridor_traffic)
        goals.traffic.recover_corridors(goals.floor, fleet, goals.tick, *tick.index);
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
    // With the pair time of impact, the steps run in phases across the fleet (#244, D6).
    const bool phases = goals.motion.settings.numerics.pair_time_of_impact &&
                        goals.motion.settings.safety_stop && steps_.enabled(mover_step::safety_stop);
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
    // Every mover took its velocity; SAFETY STOP cuts every move at once, then every mover moves,
    // and then, with every mover at its new place, each tracks its progress and arrives: an arrival
    // that snaps to its place checks the neighbors where they ended the tick.
    steps_.system<mover_step::safety_stop>().plan(tick, moving_.steps);
    for (auto &step : moving_.steps)
        run_steps<mover_step::safety_stop, mover_step::progress>(steps_, step);
    for (auto &step : moving_.steps)
        run_steps<mover_step::progress, MoverPipeline::size>(steps_, step);
}
} // namespace i4sim::detail
