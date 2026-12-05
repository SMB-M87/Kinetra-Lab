#include "i4sim/simulation/detail/mover_motion.h"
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
    // The velocity half of Kinetra's semi-implicit Euler; i4sim's time unit is its step, so
    // dt = 1. Advance is the position half.
    m.body.velocity = integrate_velocity(m.body.velocity, m.body.acceleration, 1, goals.motion.speed);
}

void Advance::run(MoverStep &step) const {
    const auto &goals = step.tick.goals;
    auto &m = goals.fleet.movers[step.mover];
    auto &tracking = goals.fleet.progress[step.mover];
    const auto before = m.body.position;
    // A slow approach moves less in a step than a float position can hold, at a fine step less
    // than half the spacing of floats above 4096 mm: added on its own, such a move is lost,
    // and the mover stands still short of its goal. advance() keeps what the sum drops.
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
    // Arrival slows continuously; a fixed 2 mm threshold would classify
    // the final approach as stalled even while it is still converging.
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
    // A live reservation can enclose the brake target. Finish braking at the
    // current position without snapping into the invalidated route.
    if (controlled && tracking.make_way_braking && length(m.body.velocity) < goals.motion.stop_speed) {
        m.destination = m.body.position;
        m.body.velocity = {};
        m.body.acceleration = {};
        m.lifecycle = MoverLifecycle::idle;
        m.route.stop();
        return;
    }
    // Snap to the destination once the mover is there, slow, and the snap touches nothing.
    if (!controlled && m.route.route().size() == 1 &&
        distance(m.body.position, m.destination) < goals.motion.scaled(arrival_distance_mm) &&
        length(m.body.velocity) < goals.motion.stop_speed &&
        goals.floor.grid().clear(m.body.position, m.destination, m.body.half_extents) && [&] {
            Body parked = m.body;
            parked.position = m.destination;
            auto touches = [&](const Body &other) {
                const auto contact = collide(parked, other, goals.motion.contact());
                return contact && contact->penetration > 0;
            };
            // SAFETY STOP stops short of the gap, so the snap closes it; it only checks that
            // the place touches no neighbor where that one stands now. So does guaranteed
            // avoidance, under which the movers move in turn: one that moved before stands
            // elsewhere than in the snapshot.
            if (step.safety_stopped || guaranteed_avoidance(goals.motion.settings))
                return std::none_of(around.neighbor_ids.begin(), around.neighbor_ids.end(),
                                    [&](std::size_t id) { return touches(goals.fleet.movers[id].body); });
            return std::none_of(around.neighbors.begin(), around.neighbors.end(), touches);
        }()) {
        m.body.position = m.destination;
        m.body.velocity = {};
        m.body.acceleration = {};
        tracking.carry = {};
        m.lifecycle = MoverLifecycle::idle;
        // The trip is over, and with it its stall: without the reset, the next goal's plan
        // reads a count from the approach to this one (#363).
        tracking.no_progress = 0;
        if (m.goal_source == GoalKind::manual)
            m.goal_source = GoalKind::automatic;
        m.route.stop();
    }
}
} // namespace i4sim::detail
