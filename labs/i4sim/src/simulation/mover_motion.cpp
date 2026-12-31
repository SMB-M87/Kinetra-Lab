#include "i4sim/simulation/detail/mover_motion.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>

namespace i4sim::detail {
using namespace kinetra;

void Accelerate::run(MoverStep &step) const {
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[step.mover];
    m.body.acceleration = m.forces.acceleration;
    m.body.velocity = integrate_velocity(m.body.velocity, m.body.acceleration, 1, goals.motion.speed);
}

void Advance::run(MoverStep &step) const {
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[step.mover];
    auto &tracking = goals.fleet.progress[step.mover];
    const auto before = m.body.position;
    advance(m.body.position, m.body.velocity, tracking.carry);
    const float moved = distance(before, m.body.position);
    m.distance += moved;
    if (m.product)
        step.tick.production.add_distance(*m.product, moved);
}

void TrackProgress::run(MoverStep &step) const {
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[step.mover];
    auto &tracking = goals.fleet.progress[step.mover];
    const float remaining = polyline_length(m.body.position, m.route.route());
    const float progress_step =
        std::clamp(remaining * progress_step_fraction, goals.motion.scaled(0.001f), goals.motion.scaled(2));
    if (remaining + progress_step < tracking.best_remaining) {
        tracking.best_remaining = remaining;
        tracking.no_progress = 0;
    }
    if (m.product)
        ++m.transport_ticks;
}

void Arrive::run(MoverStep &step) const {
    const auto &goals = step.tick.goals;
    const auto &around = *step.around;
    const bool controlled = step.controlled;
    auto &m = goals.fleet.movers[step.mover];
    auto &tracking = goals.fleet.progress[step.mover];
    if (controlled && tracking.make_way_braking && length(m.body.velocity) < goals.motion.stop_speed) {
        m.destination = m.body.position;
        m.body.velocity = {};
        m.body.acceleration = {};
        m.lifecycle = MoverLifecycle::idle;
        m.route.stop();
        return;
    }
    if (controlled || m.route.route().size() != 1 || length(m.body.velocity) >= goals.motion.stop_speed)
        return;
    const Vec2 end = trip_end(goals.floor, goals.motion, m.body, m.destination);
    if (distance(m.body.position, end) < goals.motion.scaled(arrival_distance_mm) &&
        goals.floor.grid().clear(m.body.position, end, m.body.half_extents,
                                 route_ties(goals.motion.settings)) &&
        [&] {
            Body parked = m.body;
            parked.position = end;
            auto touches = [&](const Body &other) {
                const auto contact = collide(parked, other, goals.motion.contact());
                return contact && contact->penetration > 0;
            };
            if (step.safety_stopped || guaranteed_avoidance(goals.motion.settings))
                return std::none_of(around.neighbor_ids.begin(), around.neighbor_ids.end(),
                                    [&](std::size_t id) { return touches(goals.fleet.movers[id].body); });
            return std::none_of(around.neighbors.begin(), around.neighbors.end(), touches);
        }()) {
        m.body.position = end;
        m.body.velocity = {};
        m.body.acceleration = {};
        tracking.carry = {};
        m.lifecycle = MoverLifecycle::idle;
        tracking.no_progress = 0;
        if (m.goal_source == GoalKind::manual)
            m.goal_source = GoalKind::automatic;
        m.route.stop();
    }
}
}
