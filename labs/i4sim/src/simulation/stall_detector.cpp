#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

namespace i4sim::detail {
using namespace kinetra;
namespace {
constexpr float excursion_distance_mm = 2;
constexpr unsigned oscillation_reversals = 2;
constexpr float opposing_cosine = -0.8f;
constexpr float pushing_reach = 1.6f;
constexpr float ahead_cosine = 0.2f;

StallMoverState state(const Mover &mover) {
    if (!mover.moving() || mover.operator_held)
        return StallMoverState::standing;
    const auto &coord = mover.coordination;
    if (mover.goal_source == GoalKind::making_way || mover.route.route().empty() || coord.junction_waiting ||
        coord.exit_waiting || coord.corridor_waiting || coord.corridor_retreating || coord.passing)
        return StallMoverState::busy;
    return StallMoverState::observed;
}

}

StallObservation stall_observation(const PerTickSettings &motion) {
    return {.threshold_steps = motion.stall,
            .excursion = motion.scaled(excursion_distance_mm),
            .oscillation_reversals = oscillation_reversals,
            .lookahead = std::min(motion.speed * motion.horizon +
                                      braking_distance(motion.speed, motion.acceleration_limit),
                                  std::numeric_limits<float>::max()),
            .clearance = motion.clearance(),
            .stop_speed = motion.stop_speed,
            .opposing_cosine = opposing_cosine,
            .pushing_reach = pushing_reach,
            .ahead_cosine = ahead_cosine};
}

void StallDetector::observe(const Fleet &fleet, const PerTickSettings &motion, std::uint64_t tick,
                            EventLog &log) {
    progress_.resize(fleet.movers.size());
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        progress_[i] = {m.body.position, m.destination, fleet.progress[i].no_progress, state(m)};
    }
    const auto movers = [&]() -> std::span<const StallMover> {
        observed_.resize(fleet.movers.size());
        for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
            const auto &m = fleet.movers[i];
            auto &observed = observed_[i];
            const auto &progress = progress_[i];
            assign_valid(observed.body, m.body);
            observed.target = m.route.route().empty() ? m.body.position : m.route.route().front();
            observed.destination = progress.destination;
            observed.no_progress = progress.no_progress;
            observed.state = progress.state;
        }
        return observed_;
    };
    for (const auto &event : detector_.observe(progress_, stall_observation(motion), tick, movers)) {
        keep(event, fleet.movers.at(event.mover).body.position, tick);
        if (log.recording())
            log.add({.tick = tick,
                     .kind = event.kind == StallEvent::Kind::started ? EventKind::stall_started
                                                                     : EventKind::stall_ended,
                     .movers = {event.mover, 0},
                     .stall = event.diagnosis});
    }
}

void StallDetector::keep(const StallEvent &event, Vec2 position, std::uint64_t tick) {
    if (event.kind == StallEvent::Kind::ended) {
        const auto open = std::ranges::find_if(records_, [&](const StallRecord &record) {
            return record.mover == event.mover && !record.ended;
        });
        if (open != records_.end())
            open->ended = tick;
        return;
    }
    ++stall_count_;
    records_.push_back({.mover = event.mover,
                        .started = tick,
                        .reason = event.diagnosis.reason,
                        .blocker = event.diagnosis.blocker,
                        .position = position});
    if (records_.size() <= kept_stall_records)
        return;
    const auto shortest = std::ranges::min_element(records_, [&](const StallRecord &a, const StallRecord &b) {
        return (a.ended ? a.length(tick) : std::numeric_limits<std::uint64_t>::max()) <
               (b.ended ? b.length(tick) : std::numeric_limits<std::uint64_t>::max());
    });
    records_.erase(shortest);
}

std::optional<StallDetails> StallDetector::details(std::size_t mover) const {
    if (mover >= movers_)
        throw std::out_of_range("Unknown mover");
    return detector_.episode(mover);
}
}
