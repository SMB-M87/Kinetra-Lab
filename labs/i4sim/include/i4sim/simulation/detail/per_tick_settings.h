#pragma once
// The motion settings in the units of one step, which the simulation components and Kinetra
// read. Private to the i4sim library.
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/physics.h>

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
    /// The blueprint's `length_scale`: world units per millimeter of every length and speed
    /// of `simulation_constants.h` and of the components' own constants.
    float length_scale{1};
    /// `millimeters` of a constant in world units.
    float scaled(float millimeters) const { return millimeters * length_scale; }
    /// `clearance_mm` in world units, on both axes.
    Vec2 clearance() const { return {scaled(clearance_mm), scaled(clearance_mm)}; }
    /// Whether the rounding guards are relative to their magnitudes (`NumericsSettings::relative_guards`).
    bool relative_guards() const { return settings.numerics.relative_guards; }
    /// How Kinetra sizes the rounding guards of the settings i4sim passes it: relative with
    /// `relative_guards()`, from the scaled fields otherwise.
    kinetra::ToleranceMode tolerances() const {
        return relative_guards() ? kinetra::ToleranceMode::relative : kinetra::ToleranceMode::absolute;
    }
    /// How Kinetra relaxes the time constants of Improved's and Reciprocal's steering: exactly
    /// over one step with `NumericsSettings::exact_relaxation`, linearly otherwise.
    kinetra::Relaxation relaxation() const {
        return settings.numerics.exact_relaxation ? kinetra::Relaxation::exact : kinetra::Relaxation::linear;
    }
    /// Kinetra's contact tolerances (`kinetra::ContactSettings`, in millimeters by default)
    /// in world units, for collide() and resolve_contact(): the model thresholds scaled, and
    /// the rounding guards scaled too, or relative and unscaled with `relative_guards()`.
    kinetra::ContactSettings contact() const {
        kinetra::ContactSettings result;
        result.penetration_slop *= length_scale;
        result.bounce_speed *= length_scale;
        result.tolerances = tolerances();
        if (relative_guards())
            return result;
        result.coincident_distance *= length_scale;
        result.clip_depth *= length_scale;
        result.sweep_length_floor *= length_scale;
        result.closing_speed_floor *= length_scale;
        return result;
    }
    /// Distance in world units below which places `a` and `b`, such as two goals or a goal and
    /// a parking place, count as the same: `same_point_mm` scaled, or with `relative_guards()`
    /// a rounding guard of their coordinates (`same_point_epsilons`). Places that are not the
    /// same lie far apart; only rounding parts the same place computed twice.
    float same_point(Vec2 a, Vec2 b) const;
    /// The rules of `simulation_constants.h`, in steps, under the names of their durations.
    std::uint64_t obstruction{}, replan{}, stall{}, route_recovery_backoff{}, departure_wait{},
        corridor_retry{}, passing_retry{}, passing_timeout{}, passing_resume{}, passing_sample{},
        processing{}, heatmap_period{}, right_of_way{}, stranded{}, make_way_timeout{}, make_way_retry{},
        generation{};
};
/// `settings` converted to its step, with the lengths of `simulation_constants.h` in world
/// units of `length_scale` per millimeter. Expects settings that `configure_motion` accepts.
PerTickSettings per_tick_settings(const MotionSettings &settings, float length_scale = 1);
} // namespace i4sim::detail
