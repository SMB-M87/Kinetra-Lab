#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <kinetra/simulation/physics.h>

#include <array>
#include <cmath>
#include <vector>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float passing_gap_mm = 8;
constexpr float exit_offset_mm = 16;
constexpr float formation_room_mm = 32;
PassingCoordination coordination(const PerTickSettings &motion) {
    return {.margins = {motion.scaled(passing_gap_mm), motion.scaled(exit_offset_mm),
                        motion.scaled(formation_room_mm)},
            .prediction = {motion.speed, motion.acceleration_limit, int(std::ceil(motion.horizon)),
                           int(motion.passing_sample)},
            .clearance = motion.clearance(),
            .arrival_distance = motion.scaled(arrival_distance_mm),
            .stop_speed = motion.stop_speed,
            .resume_steps = motion.passing_resume,
            .timeout_steps = motion.passing_timeout,
            .retry_steps = motion.passing_retry,
            .progress_distance = motion.passing_progress};
}

PassingMoverState state(const Fleet &fleet, std::size_t id) {
    const auto &m = fleet.movers[id];
    if (!m.moving() || m.operator_held)
        return PassingMoverState::standing;
    if (fleet.controls[id] || m.coordination.corridor_retreating || m.goal_source == GoalKind::making_way)
        return PassingMoverState::busy;
    return PassingMoverState::free;
}

PassingEnd unavailable_reason(const Fleet &fleet, const std::array<std::size_t, 2> &movers) {
    for (const auto id : movers) {
        const auto &m = fleet.movers[id];
        if (!m.moving())
            return PassingEnd::participant_stopped;
        if (m.operator_held)
            return PassingEnd::participant_held;
        if (fleet.controls[id] || m.coordination.corridor_retreating)
            return PassingEnd::traffic_control;
        if (m.goal_source == GoalKind::making_way)
            return PassingEnd::goal_changed;
    }
    return PassingEnd::participant_stopped;
}

PassingEnd factory_end(PassingOutcome outcome, PassingEnd cancelled, const Fleet &fleet,
                       const std::array<std::size_t, 2> &movers) {
    switch (outcome) {
    case PassingOutcome::completed:
        return PassingEnd::completed;
    case PassingOutcome::unavailable:
        return unavailable_reason(fleet, movers);
    case PassingOutcome::obstructed:
        return PassingEnd::obstructed;
    case PassingOutcome::no_progress:
        return PassingEnd::no_progress;
    case PassingOutcome::cancelled:
        return cancelled;
    }
    return cancelled;
}

void restore_route(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion, std::size_t id) {
    auto &m = fleet.movers[id];
    m.coordination.passing = false;
    m.route.follow(plan_route(floor, fleet, motion, id, m.destination));
    m.lifecycle = m.route.following() ? MoverLifecycle::moving : MoverLifecycle::unreachable;
    auto &tracking = fleet.progress[id];
    tracking.no_progress = tracking.replan = 0;
    tracking.best_remaining = polyline_length(m.body.position, m.route.route());
    if (id < fleet.controls.size())
        fleet.controls[id].reset();
}
}

bool PredictivePassing::enabled(const MotionSettings &settings) {
    return settings.predictive_passing && supports_predictive_passing(settings.profile);
}

std::optional<Vec2> PredictivePassing::target(std::size_t mover) const {
    if (const auto planned = coordinator_.target(mover))
        return planned->point;
    return std::nullopt;
}

std::optional<PassingDetails> PredictivePassing::details(std::size_t mover) const {
    if (!coordinator_.target(mover))
        return std::nullopt;
    for (const auto &plan : coordinator_.plans())
        for (std::size_t side = 0; side < 2; ++side)
            if (plan.movers[side] == mover)
                return PassingDetails{plan.id, plan.movers[1 - side], plan.crossing, plan.waiting[side],
                                      coordinator_.target(mover)->point};
    return std::nullopt;
}

void PredictivePassing::apply(std::span<const PassingEvent> events, PassingEnd cancelled,
                              const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
                              std::uint64_t tick, EventLog &log) {
    for (const auto &event : events) {
        if (log.recording()) {
            SimulationEvent entry{.tick = tick, .plan = event.plan, .movers = event.movers};
            switch (event.kind) {
            case PassingEventKind::formed:
                entry.kind = EventKind::passing_formed;
                entry.entry = {event.lanes[0].entry, event.lanes[1].entry};
                entry.exit = {event.lanes[0].exit, event.lanes[1].exit};
                break;
            case PassingEventKind::crossing:
                entry.kind = EventKind::passing_crossing;
                break;
            case PassingEventKind::ended:
                entry.kind = EventKind::passing_ended;
                entry.end = factory_end(*event.outcome, cancelled, fleet, event.movers);
                break;
            }
            log.add(entry);
        }
        if (event.kind == PassingEventKind::ended)
            for (const auto id : event.movers)
                restore_route(floor, fleet, motion, id);
    }
}

void PredictivePassing::cancel(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
                               std::size_t mover, std::uint64_t tick, EventLog &log) {
    if (!coordinator_.target(mover))
        return;
    apply(coordinator_.cancel(mover), PassingEnd::goal_changed, floor, fleet, motion, tick, log);
}

void PredictivePassing::disable(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
                                std::uint64_t tick, EventLog &log) {
    apply(coordinator_.clear(), PassingEnd::disabled, floor, fleet, motion, tick, log);
}

void PredictivePassing::coordinate(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion,
                                   std::uint64_t tick, EventLog &log) {
    if (!enabled(motion.settings)) {
        disable(floor, fleet, motion, tick, log);
        return;
    }
    std::vector<PassingMover> movers;
    movers.reserve(fleet.movers.size());
    for (std::size_t id = 0; id < fleet.movers.size(); ++id) {
        const auto &m = fleet.movers[id];
        const bool in_plan = coordinator_.target(id).has_value();
        const Vec2 heading = in_plan || m.route.route().empty()
                                 ? Vec2{}
                                 : normalized(m.route.route().front() - m.body.position);
        movers.push_back({m.body, heading, m.destination, state(fleet, id)});
    }
    const auto contact = motion.contact();
    const auto lanes_clear = [&](std::size_t, Vec2 from, Vec2 to, Vec2 half) {
        if (!floor.grid().clear(from, to, half, route_ties(motion.settings)))
            return false;
        Body moving;
        moving.shape = Shape::box;
        moving.position = from;
        moving.half_extents = half;
        for (const auto &zone : floor.zones()) {
            Body obstacle;
            obstacle.shape = Shape::box;
            obstacle.motion = Motion::fixed;
            obstacle.position = zone.center;
            obstacle.half_extents = zone.half_extents + motion.clearance();
            if (sweep_translation(moving, to, obstacle, contact))
                return false;
        }
        return true;
    };
    const auto events = coordinator_.step(movers, coordination(motion), lanes_clear);
    apply(events, PassingEnd::goal_changed, floor, fleet, motion, tick, log);
    for (const auto &plan : coordinator_.plans())
        for (const auto id : plan.movers) {
            fleet.movers[id].coordination.passing = true;
            const auto target = *coordinator_.target(id);
            fleet.controls[id] = TrafficControl{passing_control, target.point, target.waiting};
        }
}
}
