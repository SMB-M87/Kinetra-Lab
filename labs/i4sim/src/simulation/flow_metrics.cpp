#include "i4sim/simulation/flow_metrics.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace i4sim {
namespace {
bool positive(double value) {
    return std::isfinite(value) && value > 0;
}
} // namespace

FlowMetrics::FlowMetrics(FlowLimits limits) : limits_(limits) {
    if (!positive(limits.waiting_speed) || !positive(limits.arrival_distance) ||
        !positive(limits.progress_distance) || !positive(limits.stuck_seconds))
        throw std::invalid_argument("Invalid flow limits");
}

void FlowMetrics::observe(const Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    if (!started_) {
        tracks_.resize(movers.size());
        started_ = true;
    } else if (tracks_.size() != movers.size()) {
        throw std::invalid_argument("FlowMetrics observes one simulation");
    }
    ++observations_;
    const auto &motion = simulation.motion_settings();
    const auto stuck_steps = steps_in(limits_.stuck_seconds, motion);
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto &mover = movers[i];
        auto &track = tracks_[i];
        if (!mover.moving() || mover.operator_held) {
            track.active = track.stuck = false;
            continue;
        }
        const float remaining = kinetra::distance(mover.body.position, mover.destination);
        const bool arriving = remaining <= limits_.arrival_distance;
        if (waiting_for_progress(mover, motion.steps_per_second, limits_))
            ++waiting_ticks_;
        // Progress is measured against the best distance so far, not the latest one, so
        // moving back and forth without getting closer counts as no progress. A new goal
        // or the final approach starts a fresh measurement.
        if (!track.active || kinetra::distance(track.destination, mover.destination) > 0 || arriving ||
            remaining < track.best - limits_.progress_distance) {
            track.destination = mover.destination;
            track.best = remaining;
            track.since = observations_;
            track.active = true;
        }
        track.stuck = observations_ - track.since + 1 >= stuck_steps;
        track.ever_stuck = track.ever_stuck || track.stuck;
    }
}

std::size_t FlowMetrics::stuck_movers() const {
    return std::size_t(
        std::count_if(tracks_.begin(), tracks_.end(), [](const Track &t) { return t.ever_stuck; }));
}

std::size_t FlowMetrics::stuck_now() const {
    return std::size_t(std::count_if(tracks_.begin(), tracks_.end(), [](const Track &t) { return t.stuck; }));
}
} // namespace i4sim
