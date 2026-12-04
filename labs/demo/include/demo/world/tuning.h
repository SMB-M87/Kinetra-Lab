#pragma once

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

/// The switches of the numerical foundation (#244): one flag per behavior change of its plan,
/// each off by default so that a run keeps today's results, until the plan's last step turns
/// every one on, removes it and records once (D10). Set only by a bench variant's `numerics`
/// object; no debug row shows it.
struct NumericsSettings {
    /// Step 4 (D7): every rounding guard of Kinetra's steering, avoidance and contacts relative
    /// to the magnitudes it compares (`kinetra::ToleranceMode::relative`), and none of them
    /// scaled by the simulation's `length_scale` any more. Model thresholds keep their world
    /// units. Off: every guard absolute, as before.
    bool relative_guards{};
    /// Step 10 (S5): the rules that counted in ticks count in seconds, each at the value it had
    /// at Demo's 120 ticks per second (`reference_tick_seconds`), so that a run at 120 ticks
    /// per second is unchanged bit for bit and another tick rate keeps the same rules: the
    /// passing lane guard's sample interval, the progress a passing plan must make, the time
    /// within which reciprocal avoidance escapes an overlap, the wander angle's drift, which
    /// becomes a random walk whose spread per second does not depend on the tick, and the
    /// command interval of a follow script (Fleet, Swarm), which keeps its remainder instead
    /// of rounding up to whole ticks. Off: each per tick, as before.
    bool rules_in_seconds{};
    /// Found by step 10's convergence check: an agent arrives at the state after the world's
    /// step that reached its goal, at the end of the tick (D3's phases), and not in the next
    /// tick's navigation, after the showcase script has already given its next command. Off:
    /// a leg that reached its goal in the tick before a command loses its arrival, which a
    /// coarser tick does more often.
    bool arrival_after_move{};
    /// Step 9 (S6, D8): the simulation computes near its own origin (Simulation::origin()),
    /// the corner of a terrain chunk, rather than at world coordinates. arrange() puts it at
    /// the chunk that holds its navigation area's center, so a layout moved by whole chunks
    /// runs bit for bit as the unmoved one; in Terrain, stream() moves it to the player's chunk
    /// once the player is more than Simulation::rebase_chunks chunks from it (a floating
    /// origin). 32,768 units out floats step by 1/256 of a unit, more than the contact slop;
    /// near the origin by at most 1/32,768. Read by arrange() and stream(). Off: the
    /// simulation's origin is the world's, as before.
    bool local_origin{};
    /// Found by step 10's convergence check (Doorway at 60 ticks per second, decided by the
    /// user on 2026-12-04): an agent whose avoidance of movers pushed it off its route, so far
    /// that the way to its next waypoint is no longer clear of terrain, plans its route again
    /// from where it is, at most every Agent::off_route_replan_seconds, rather than steer
    /// straight into the terrain the route went around. A model change. Off: it follows the
    /// route it has until the next plan.
    bool replan_off_route{};
};

/// The tick, in seconds, at which Demo's rules that once counted in ticks were tuned: one tick
/// at 120 ticks per second, as a float, which is what the simulation receives as its step.
/// NumericsSettings::rules_in_seconds keeps each such rule at its value at this tick.
inline constexpr float reference_tick_seconds = float(1.0 / 120);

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
    /// The numerical foundation's switches, every one off by default.
    NumericsSettings numerics;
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
};

/// Throws std::invalid_argument unless every value is finite, `max_speed`,
/// `max_acceleration`, `response_time`, `horizon`, `range` and `reach` are positive, the
/// other values are not negative, and `mode` is one of the WanderMode enumerators.
void validate(const Tuning &tuning);

} // namespace demo
