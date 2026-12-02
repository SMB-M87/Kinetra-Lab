#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <span>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;

void MotionStep::run(Goals &goals, Production &production) {
    auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    // With coordination on, every route is prepared before coordination reads them.
    const bool prepare_together = (motion.settings.junction_traffic && goals.floor.junction_count() > 0) ||
                                  (motion.settings.corridor_traffic && goals.floor.corridor_count() > 0) ||
                                  (PredictivePassing::enabled(motion.settings) && fleet.movers.size() > 1);
    MotionTick tick{goals, production};
    // Decided from the state the last tick left, before any route preparation of this tick.
    right_of_way_.run(tick);
    if (prepare_together)
        for (std::size_t i = 0; i < fleet.movers.size(); ++i)
            follow_route(goals, i);
    snapshot_.run(tick);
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
    neighbors_.begin_tick(fleet.movers.size());
    steering_.begin_tick(fleet.movers.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        auto &m = fleet.movers[i];
        if (!m.product)
            ++m.idle_ticks;
        if (m.held || !m.moving())
            continue;
        if (!prepare_together && !follow_route(goals, i))
            continue;
        MoverStep step{tick, i};
        neighbors_.run(step);
        ChooseTarget{}.run(step);
        steering_.run(step);
        Accelerate{}.run(step);
        safety_stop_.run(step);
        Advance{}.run(step);
        TrackProgress{}.run(step);
        Arrive{}.run(step);
    }
    contacts_.run(tick);
}

bool MotionStep::follow_route(Goals &goals, std::size_t i) {
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    if (m.held || !m.moving())
        return false;
    // Congestion includes this mover's footprint; it is not evidence that
    // its route is obstructed. Replan only after sustained lack of progress.
    const bool temporary = m.goal == GoalKind::making_way;
    if (!temporary && !m.detour && ++tracking.replan >= goals.motion.replan &&
        tracking.no_progress >= goals.motion.obstruction) {
        auto route = plan_route(goals.floor, goals.fleet, goals.motion, i, m.destination);
        if (!route.empty()) {
            m.route = std::move(route);
            tracking.best_remaining = polyline_length(m.body.position, m.route);
        }
        tracking.replan = 0;
    }
    if (m.route.empty()) {
        goals.set(m, m.destination);
        if (m.lifecycle == MoverLifecycle::unreachable)
            return false;
    }
    if (++tracking.no_progress >=
            goals.motion.stall + std::min(recovery_backoff_limit, tracking.recovery_attempts) *
                                     goals.motion.recovery_backoff &&
        goals.motion.settings.recovery && !temporary) {
        recover_route(goals.floor, goals.fleet, i);
        ++tracking.recovery_attempts;
    }
    while (m.route.size() > 1 && distance(m.body.position, m.route.front()) < waypoint_reach_mm &&
           goals.floor.grid().clear(m.body.position, m.route[1], m.body.half_extents) &&
           (!temporary || MakeWay::shortcut_clear(goals, m, std::span(m.route).subspan(1))))
        m.route.erase(m.route.begin());
    return true;
}

} // namespace i4sim::detail
