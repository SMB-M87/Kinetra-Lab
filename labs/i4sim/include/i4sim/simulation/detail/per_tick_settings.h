#pragma once
// The motion settings in the units of one step, which the simulation components and Kinetra
// read. Private to the i4sim library.
#include "i4sim/simulation/model.h"

#include <cstdint>

namespace i4sim::detail {
/// `MotionSettings` converted to the current step, once per `configure_motion`: speeds in
/// millimeters per step, accelerations in millimeters per step squared, and every rule of
/// `simulation_constants.h` as a count of steps (`steps_in`). At the default 200 steps per
/// second each value is the one the factory used before the physical time step, exactly.
struct PerTickSettings {
    /// The public settings, physical, for the profile and the policy switches. Components
    /// read speed, acceleration limit and horizon from the fields below, never from here.
    MotionSettings settings;
    /// Top speed in millimeters per step, acceleration limit in millimeters per step squared,
    /// and prediction horizon in steps.
    float speed{}, acceleration_limit{}, horizon{};
    /// Speed in millimeters per step below which a mover counts as standing still.
    float stop_speed{};
    /// The steering's response time and priority steering's border lookahead, in steps.
    float response_time{}, border_lookahead{};
    /// Steps a mover coasts before it brakes, and within which an overlapping pair comes apart.
    float reaction{};
    /// Speed in millimeters per step above which the steering looks along a mover's velocity,
    /// and at which priority steering drives a mover out of a border.
    float travel_speed{}, border_strength{};
    /// One full push of priority steering, in millimeters per step squared.
    float push_acceleration{};
    /// A cut by SAFETY STOP of at most this many millimeters in a step is not counted.
    float negligible_cut{};
    /// Approach in millimeters that counts as progress of a passing plan.
    float passing_progress{};
    /// Share of the preferred speed that Reciprocal's avoidance adds to the right in one step.
    float passing_bias{};
    /// The rules of `simulation_constants.h`, in steps, under the names of their durations.
    std::uint64_t obstruction{}, replan{}, stall{}, route_recovery_backoff{}, departure_wait{},
        corridor_retry{}, passing_retry{}, passing_timeout{}, passing_resume{}, passing_sample{},
        processing{}, heatmap_period{}, right_of_way{}, stranded{}, make_way_timeout{}, make_way_retry{},
        generation{};
};
/// `settings` converted to its step. Expects settings that `configure_motion` accepts.
PerTickSettings per_tick_settings(const MotionSettings &settings);
} // namespace i4sim::detail
