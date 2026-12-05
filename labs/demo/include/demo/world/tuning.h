#pragma once

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/path_smoothing.h>

/// Values of the Demo simulation that can change while it runs: how movers accelerate and avoid
/// each other, and how agents wander. The defaults are the simulation's former literals, so an
/// untouched Tuning reproduces the simulation as it was before the values became adjustable.
namespace demo {

/// How an agent without a commanded goal roams around its home.
enum class WanderMode {
    /// Steer toward a point on a circle ahead of the agent; no route is planned.
    steering,
    /// Plan one short navigation route after another.
    route,
};

/// Distance from its target, in world units, at which a mover starts to slow down.
inline constexpr float slow_radius = 1;
/// Distance from its target, in world units, at which a mover stands still. Together with
/// slow_radius it shapes arrival, which is not tuned: a stop radius at or above the slow
/// radius is invalid for the steering code.
inline constexpr float stop_radius = 0.08f;

/// The tick, in seconds, at which Demo's rules that once counted in ticks were tuned: one tick
/// at 120 ticks per second, as a float, which is what the simulation receives as its step.
/// Each such rule keeps its value at this tick at every tick rate (#244, S5): the passing lane
/// guard's sample interval and progress, the time within which reciprocal avoidance escapes an
/// overlap, the wander angle's drift and a follow script's command interval.
inline constexpr float reference_tick_seconds = float(1.0 / 120);

/// The switches of geometry and avoidance with a guarantee (#245): one flag per step of its
/// plan, each off by default so that a run keeps today's results bit for bit, until the plan's
/// last step turns every one on, removes it and records once. Set only by a bench variant's
/// `geometry` object; no debug row shows it.
struct GeometrySettings {
    /// Step 3 (D4): reciprocal avoidance decides its signs exactly (kinetra::Predicates::exact):
    /// which side of a half-plane a candidate velocity lies on and which tangent a pair of
    /// circles takes. Off: as the solver rounds (Predicates::filtered).
    bool exact_predicates{};
    /// Step 4 (D3): the world sweeps turning boxes and polygons by conservative advancement
    /// (kinetra::RotationalSweep::on), so a turning agent or prop no longer tunnels between the
    /// correction passes. Off: translation sweeps only.
    bool rotational_sweep{};
    /// Step 7 (D1, D2): the agents' reciprocal avoidance keeps them apart by construction
    /// (kinetra::AvoidanceGuarantee::hard). Awake agents cooperate; the player, the props and
    /// sleeping agents are noncooperative, the sleeping ones fixed; each agent is given every
    /// mover its guarantee needs (kinetra::guarantee_bounds()). Only with reciprocal avoidance.
    /// Off: ORCA planes with the minimax relaxation.
    bool guaranteed_avoidance{};
    /// Step 9: a deliberate fault in the guarantee (kinetra::GuaranteeMutation), for the mutation
    /// check that shows the guarantee gate fails when the guarantee breaks. Only with
    /// `guaranteed_avoidance`. Never for a run that measures the agents:
    /// kinetra::GuaranteeMutation::none, the default, is the guarantee.
    kinetra::GuaranteeMutation guarantee_mutation{kinetra::GuaranteeMutation::none};
};

/// Motion limits and local avoidance of the agents and of a player that follows a route, in
/// world units and seconds.
struct MotionTuning {
    /// Top speed in units per second.
    float max_speed{4};
    /// Largest acceleration in units per second squared.
    float max_acceleration{12};
    /// Seconds a mover takes to reach the velocity it wants.
    float response_time{0.25f};
    /// Legacy steering only: seconds of travel that are checked for obstacles.
    float lookahead{0.8f};
    /// Extra gap kept from other bodies, in world units.
    float clearance{0.05f};
    /// Legacy steering of agents only: personal space in world units; zero switches
    /// separation off.
    float separation_radius{1.6f};
    /// Legacy steering of agents only: how hard a neighbor at zero distance pushes an agent
    /// away, as a fraction of max_acceleration; the push fades out toward separation_radius.
    float separation_weight{0.65f};
    /// Reciprocal avoidance only: seconds ahead in which conflicts are predicted.
    float horizon{1.5f};
    /// Reciprocal avoidance only: fraction of the wanted speed added toward the right-hand
    /// passing side near neighbors ahead; zero switches the preference off.
    float passing_bias{0.05f};
    /// Geometry and avoidance with a guarantee (#245), every switch off by default.
    GeometrySettings geometry;
};

/// The switches of paths and path smoothing (#247): how the routes of trips (every agent's
/// commanded travel and route wander, and the player's walk) are smoothed and followed. Off by
/// default, so that a run keeps today's results bit for bit, until the plan's last step turns
/// smoothing on, removes the switch and records once. Set only by a bench variant's `paths`
/// object; no debug row shows it.
///
/// Demo's choice, which the last step turns on (settled with the user on 2026-12-04): the taut
/// path in the corridor rounded by a centripetal Catmull-Rom spline, `funnel_catmull_rom`,
/// followed by pure pursuit.
struct PathSettings {
    /// Step 5: how a planned route is smoothed (kinetra::smooth_path()). Off:
    /// kinetra::PathSmoothing::none, the planner's waypoints.
    kinetra::PathSmoothing smoothing{kinetra::PathSmoothing::none};
    /// Step 5: a trip steers by pure pursuit along its route (kinetra::pursuit_target()), with
    /// the look-ahead of visible_route_target(), instead of that policy. Off by default.
    bool pursuit{};
    /// Step 11: commanded travellers of one destination group steer along a shared flow field
    /// (FlowFields) instead of a route each, and plan a route of their own within
    /// `flow_field_radius` of their goal. Off by default.
    bool flow_fields{};
    /// Step 11: travellers a destination group needs for a field; at least 2.
    int flow_field_agents{2};
    /// Step 11: how close, in units times the simulation's `length_scale`, a goal lies to its
    /// group's anchor to share its field, and how close to its own goal an agent leaves the
    /// field for a route of its own; zero or more. Zero shares a field only among equal goals,
    /// the design's D7.
    float flow_field_radius{4};
    /// Step 12: Fleet's and Swarm's agents take their formation's slots by least total squared
    /// distance (kinetra::min_cost_assignment()) at every command, and with reciprocal avoidance
    /// hold them by the slot's velocity (kinetra::track_slot()) instead of a leg to a point half a
    /// second ahead (FollowScript). Off by default: agent i keeps slot i.
    bool slot_assignment{};
};

/// How agents wander, in world units, seconds and radians.
struct WanderTuning {
    /// Steering (default) or planned routes; commanded travel always plans a route.
    WanderMode mode{WanderMode::steering};
    /// Home range: the distance from its home beyond which an agent turns back.
    float range{12};
    /// Steering wander only: distance of the wander circle ahead of the agent. The circle's
    /// radius is half of it, so the agent always aims at a point ahead of itself.
    float reach{3};
    /// Steering wander only: largest drift of the wander angle in radians per second. Zero
    /// keeps an agent on a fixed arc; larger values make its course more erratic.
    float jitter{4};
};

/// Everything a debug menu can change in a running simulation.
struct Tuning {
    MotionTuning motion;
    WanderTuning wander;
    /// Paths and their smoothing (#247), every switch off by default.
    PathSettings paths;
};

/// Throws std::invalid_argument unless every value is finite, `max_speed`,
/// `max_acceleration`, `response_time`, `horizon`, `range` and `reach` are positive, the
/// other values are not negative, `mode` is one of the WanderMode enumerators and the path
/// smoothing one of kinetra::PathSmoothing's.
void validate(const Tuning &tuning);

} // namespace demo
