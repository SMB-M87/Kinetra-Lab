#pragma once
// Tuning values shared by the i4sim simulation components. Positions are in millimeters,
// speeds in millimeters per second and durations in seconds; `per_tick_settings()` converts them
// to the current step, at 200 steps per second to the tick counts of the factory before the
// physical time step.
//
// Each value replaces a literal that was repeated in the code. The golden and pressure
// suites pin the exact results, so a changed value is a behavior change. Every length and
// speed here is in millimeters of a blueprint at `Blueprint::length_scale` 1; the components
// multiply them by the scale (`PerTickSettings::scaled`, `FloorPlan::length_scale`), so that a
// floor scaled by a power of two runs bit for bit alike.
#include <kinetra/simulation/math.h>

#include <cstdint>

namespace i4sim::detail {
/// Clearance in millimeters added per axis around a footprint when checking routes, zones
/// and parking places; also the steering clearance between movers.
inline constexpr float clearance_mm = 2;

/// The gap in millimeters that SAFETY STOP, and guaranteed avoidance in its place (#245), keep
/// between a mover and a border, which a mover may touch, as at a parking place against a
/// wall, but not cross: twice the rounding of a position on the largest floor. Sized as a
/// rounding guard, it acts as a model threshold, so it stays in millimeters though every other
/// guard is relative (#244, D7): derived from the coordinates, as half a float epsilon of them,
/// it changes results beyond rounding, Improved's products per hour on 4320x2400 by -4 %
/// [-7, -1] over ten seeds.
inline constexpr float border_gap_mm = 0.001f;

/// Speed in millimeters per second below which a mover counts as standing still.
inline constexpr double stop_speed_mm_s = 10;
/// Distance in millimeters below which two goal positions count as the same place, and a mover
/// that stands this close to its parking place counts as standing on it.
inline constexpr float same_point_mm = 0.05f;
/// The same for two places compared by `PerTickSettings::same_point()`: this many float epsilons
/// of their largest coordinate (`kinetra::rounding_guard`). The largest power of two whose guard
/// on the largest floor, 8640 mm, stays within `same_point_mm`: 0.033 mm.
inline constexpr float same_point_epsilons = 32;
/// Distance in millimeters below which a mover counts as arrived at a target.
inline constexpr float arrival_distance_mm = 0.1f;
/// Distance in millimeters at which a route waypoint counts as reached, so the mover can
/// head for the next one when the straight line there is clear.
inline constexpr float waypoint_reach_mm = 3;
/// Margin in millimeters beyond a mover's reach within which its borders are searched: beyond
/// the steering reach for the borders it steers around, beyond its own corner for the borders
/// it may touch.
inline constexpr float border_search_margin_mm = 10;
/// How much wider, in millimeters on each side, a mover's border query is than the area it
/// needs (the slack of its `kinetra::WideQuery`): the borders it finds serve until the
/// mover's area leaves the wider square, which at the default 2 mm per step is at least 16
/// steps later. It changes only how often the border index is asked, never which borders a
/// mover finds.
inline constexpr float border_slack_mm = 32;

/// Seconds without route progress after which a mover counts as an obstacle for others'
/// route refinement, and after which its own route may be replanned.
inline constexpr double obstruction_seconds = 0.5;
/// Seconds between two replanning attempts of a mover that makes no progress.
inline constexpr double replan_seconds = 0.5;
/// Seconds without route progress used by corridor recovery, route recovery and the
/// stall detector.
inline constexpr double stall_seconds = 0.6;
/// Extra seconds route recovery waits per earlier attempt, so a mover that keeps failing
/// does not plan a Navigation route every step.
inline constexpr double route_recovery_backoff_seconds = 0.15;
/// Number of earlier attempts after which the route recovery wait stops growing.
inline constexpr unsigned route_recovery_backoff_limit = 10;
/// Seconds DEPARTURE CHECK keeps a queued mover waiting for a checked route. Longer than any
/// wait measured on the bundled floors (3.36 s), and as long as a make-way trip may last,
/// so a mover sealed in for good still departs and its stall can be observed.
inline constexpr double departure_wait_seconds = 10 * stall_seconds;
/// Seconds a corridor waits after a recovery ended before it tries a new one.
inline constexpr double corridor_retry_seconds = 0.6;
/// Seconds a mover waits after its passing plan failed (obstructed, without progress, or a
/// participant stopped, was held or came under traffic control) before it may join a new
/// one. A completed plan, a new goal and switching passing off impose no wait; switching it
/// off also ends the waits that are running.
inline constexpr double passing_retry_seconds = 0.6;
/// Seconds a passing plan may go without its participants getting closer to their targets.
inline constexpr double passing_timeout_seconds = 1.2;
/// Seconds the lane ahead of a waiting passing participant must stay clear before it drives
/// on, so a mover passing close by does not make it start and stop in turn.
inline constexpr double passing_resume_seconds = 0.1;
/// Seconds between two predicted positions of another mover in the passing lane check; at
/// the default speed a mover moves 8 mm in it, far less than any footprint.
inline constexpr double passing_sample_seconds = 0.02;
/// Seconds one producer interaction takes, as in the original factory.
inline constexpr double processing_seconds = 5;
/// Heatmap weights are refreshed on the first step of every period of this many seconds.
inline constexpr double heatmap_period_seconds = 0.05;
/// Seconds a pushed-back mover keeps the right of way: four stall windows, the best of the
/// windows measured under the prototype's return rule (design: stall remedies in the engine).
inline constexpr double right_of_way_seconds = 4 * stall_seconds;
/// Seconds a yielding mover may stand still on its own, or drive without route progress,
/// after its make-way trip ended before it is given back to the factory.
inline constexpr double stranded_seconds = 2 * stall_seconds;
/// Longest make-way trip, and the wait before a blocker may be asked again, in seconds.
inline constexpr double make_way_timeout_seconds = 10 * stall_seconds, make_way_retry_seconds = 0.15;
/// Time constant in seconds of the steering's approach to its desired velocity: of
/// kinetra::steer() (Improved, and the seek of Reciprocal), and of the seek of Original and
/// RVO, which closed the gap in one step of the factory before the physical time step.
inline constexpr double response_seconds = 0.005;
/// Seconds a mover is taken to coast before it brakes, in the stopping distances of junction
/// and corridor traffic, and the seconds within which Reciprocal's avoidance takes an
/// overlapping pair apart: one step of the factory before the physical time step.
inline constexpr double reaction_seconds = 0.005;
/// Share of its preferred speed that Reciprocal's avoidance adds toward a mover's right-hand
/// side per `reaction_seconds` when a neighbor lies ahead (`AvoidanceSettings::passing_bias`).
/// The avoidance adds it to the velocity the mover wants one step on, so per step it shrinks
/// with the step, as that step's acceleration does: 4000 mm/s² at the default speed.
inline constexpr double passing_bias_share = 0.05;
/// Seconds between two products the workload opens: one a step before the physical time step.
inline constexpr double generation_seconds = 0.005;
/// Speed in millimeters per second above which the steering looks ahead along a mover's
/// velocity; at or below it, along the velocity the mover wants (`Steering::travel_speed`).
inline constexpr double travel_speed_mm_s = 40;
/// Acceleration in millimeters per second squared of one full push of priority steering: its
/// predictive force, and its push out of an overlap (`PrioritySteering::push_acceleration`).
inline constexpr double push_acceleration_mm_s2 = 40000;
/// Speed in millimeters per second at which priority steering drives a mover out of a border
/// it penetrates by `border_distance_mm` or more.
inline constexpr double border_strength_mm_s = 2000;
/// Depth in millimeters at which the push out of a border reaches its full strength.
inline constexpr float border_distance_mm = 2;
/// A cut by SAFETY STOP of at most this many millimeters per second is the end of an
/// approach that steering already slows, not a stop: it is applied but not counted.
inline constexpr double negligible_cut_mm_s = 2;
/// Seconds of travel at the top speed by which the summed distance of a passing plan's
/// participants to their targets must shrink to count as progress: 0.1 mm at 400 mm/s.
inline constexpr double passing_progress_seconds = 0.00025;
/// How far ahead in seconds priority steering damps the approach speed toward a wall.
inline constexpr double border_lookahead_seconds = 0.01;
/// Share of the remaining route length that counts as progress, so the slowing final
/// approach still counts as converging.
inline constexpr float progress_step_fraction = 0.05f;

/// Distance in millimeters a mover at `speed` needs to stop when it brakes with `force`, both
/// per step or both per second: the `speed * speed / force` bound the coordination code
/// reserves.
constexpr float braking_distance(float speed, float force) {
    return speed * speed / force;
}
} // namespace i4sim::detail
