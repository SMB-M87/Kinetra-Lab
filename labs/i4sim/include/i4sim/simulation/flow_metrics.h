#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/progress_windows.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace i4sim {
/// Thresholds that decide when a mover counts as waiting or stuck.
struct FlowLimits {
    /// Speed below which a mover with an active goal waits, in mm/s.
    double waiting_speed{10};
    /// Distance to the destination within which slow motion is the final approach and
    /// not waiting, in mm.
    float arrival_distance{10};
    /// Distance by which a mover must get closer to its destination to count as
    /// progress, in mm.
    float progress_distance{10};
    /// Seconds without progress after which a mover with an active goal counts as stuck,
    /// counted in observations, one per step at the step of the observed simulation.
    double stuck_seconds{10};
    /// The waiting measure by displacement (#243's D7): a window of `waiting_window` seconds
    /// of simulated time counts as waiting for a mover that had an active goal, was outside
    /// its final approach (`arrival_distance`) at every tick of it and ended it within
    /// `waiting_distance` millimeters of where it started it; see kinetra::ProgressWindows.
    /// 0.1 s and 1 mm keep the waiting speed of 10 mm/s.
    double waiting_window{0.1};
    float waiting_distance{1};
};

/// Whether a mover with an active goal is below the waiting speed and outside its final
/// approach, for a mover of a simulation at `steps_per_second`.
inline bool waiting_for_progress(const Mover &mover, unsigned steps_per_second,
                                 const FlowLimits &limits = {}) {
    // The speed limit converted to the step, as the mover's velocity is per step.
    const auto waiting_speed = float(limits.waiting_speed / steps_per_second);
    return mover.moving() && !mover.operator_held && kinetra::length(mover.body.velocity) < waiting_speed &&
           kinetra::distance(mover.body.position, mover.destination) > limits.arrival_distance;
}

/// Measures traffic flow of one running simulation from its public state.
///
/// Call `observe` once after every `Simulation::tick`, always with the same simulation.
/// A mover has an *active goal* while it is `moving` and not held by the operator. The metrics
/// only read the simulation, so observing never changes a run.
class FlowMetrics {
  public:
    /// Throws `std::invalid_argument` when a distance, speed, `stuck_seconds` or
    /// `waiting_window` is not finite and positive.
    explicit FlowMetrics(FlowLimits limits = {});
    /// Adds the state after the latest tick. Throws `std::invalid_argument` when the
    /// simulation has a different number of movers than the first one observed.
    void observe(const Simulation &simulation);
    /// Mover-ticks with an active goal, a speed below `waiting_speed` and more than
    /// `arrival_distance` from the destination.
    std::uint64_t waiting_ticks() const { return waiting_ticks_; }
    /// Mover-seconds waiting by displacement: the windows of `FlowLimits::waiting_window` in
    /// which a mover with an active goal, outside its final approach throughout, moved no
    /// more than `waiting_distance`. It reads positions at fixed simulated times, so it holds
    /// at every step, where `waiting_ticks()` reads one step's speed.
    double waiting_by_displacement() const { return windows_.waiting_seconds(); }
    /// Mover-ticks with an active goal, the time against which waiting is a share.
    std::uint64_t active_goal_ticks() const { return active_goal_ticks_; }
    /// Distinct movers that were stuck at least once: with an active goal, their
    /// straight-line distance to the destination did not drop `progress_distance` below
    /// its best value for `stuck_seconds` of observations. This covers standing still as well
    /// as moving back and forth without getting closer. A detour that leads away from the
    /// destination for that long also counts. A mover within `arrival_distance` of its
    /// destination is in its final approach and never counts, even if it stays there.
    std::size_t stuck_movers() const;
    /// Movers that were stuck at the latest observation.
    std::size_t stuck_now() const;

  private:
    struct Track {
        kinetra::Vec2 destination;
        float best{};
        std::uint64_t since{};
        bool active{}, stuck{}, ever_stuck{};
    };
    FlowLimits limits_;
    std::vector<Track> tracks_;
    bool started_{};
    std::uint64_t observations_{}, waiting_ticks_{}, active_goal_ticks_{};
    kinetra::ProgressWindows windows_;
    /// What windows_ observes of each mover; refilled every observation.
    std::vector<kinetra::ProgressSample> samples_;
};
} // namespace i4sim
