#pragma once

#include "demo/input/player_control.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/motion_aids.h"
#include "demo/world/player_walker.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/steering.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace demo {
class PassingAdapter;

/// What every mover's steering in one tick shares: the settings and the snapshot of the
/// moving bodies that all of them read, so the order in which agents steer cannot matter.
/// PrepareTick fills it. Its movers are numbered by mover index (BodyStore::movers()).
struct TickSnapshot {
    kinetra::Steering steering;
    kinetra::AvoidanceSettings avoidance;
    /// The moving bodies at the start of the tick, by mover index; sleeping agents as fixed,
    /// still bodies.
    std::vector<kinetra::Body> bodies;
    /// Per moving body: whether it shares the avoidance effort (an awake agent).
    std::vector<bool> cooperative;
    /// The snapshot's bounds, for neighbor queries; PrepareTick gives it a cell of 4 units
    /// times the length scale.
    kinetra::SpatialGrid neighbors{4};
    /// Largest bounding radius and speed in the snapshot (the speed at least the top
    /// speed), which bound how far away a neighbor can still matter.
    float largest_radius{};
    float largest_speed{};
    /// With guaranteed avoidance (GeometrySettings::guaranteed_avoidance), the largest distance on
    /// an axis from a mover's position to the edge of its kinetra::guarantee_bounds(); zero
    /// without. Two movers whose positions lie further apart than twice this on an axis need no
    /// hard constraint on each other.
    float guarantee_reach{};
    /// The separation of the agents under legacy steering, from the tuning; the player keeps
    /// none.
    float separation_radius{}, separation_weight{};
};

/// One body that the steering of a tick steered, with what it read beyond the snapshot.
struct SteeredBody {
    /// The body's mover index (BodyStore::movers()).
    std::size_t mover{};
    /// The point the steering headed for.
    kinetra::Vec2 target{};
    /// Whether its local avoidance also looked at the terrain near it.
    bool avoids_terrain{};
    /// Whether it met that terrain through the guarantee's hard constraints alone
    /// (kinetra::AvoidanceAgent::hard_only): an agent on a route under guaranteed avoidance,
    /// whose route already keeps it clear of terrain.
    bool terrain_hard_only{};
    /// The velocity its reciprocal avoidance prefers instead of seeking `target`: a formation
    /// slot's (TickContext::slot_velocities); none for every other body.
    std::optional<kinetra::Vec2> velocity{};
};

/// What the steering of one tick read: kept after the tick, so that ReplaySteering can fill
/// the SteeringRecord again, for other bodies or layers, while no tick runs.
struct SteeringInputs {
    /// The tick's length.
    float dt{};
    /// Whether agents used reciprocal avoidance rather than legacy steering.
    bool reciprocal_avoidance{};
    /// The settings and the snapshot of the moving bodies.
    TickSnapshot snapshot;
    /// Every body the tick steered: the awake agents, and the player while it walked.
    std::vector<SteeredBody> steered;
};

/// What the systems of one simulation tick work on, and what they hand each other: made anew for
/// every tick by Simulation::update(). The references are the simulation's parts and must outlive the
/// run; distances are world units, times seconds.
struct TickContext {
    /// The tick's length.
    float dt;
    /// World units per unit of the simulation's own lengths (Simulation's `length_scale`).
    float length_scale{1};
    /// The player's input of this tick.
    const PlayerControl &control;
    /// The motion and wander values, validated before the tick.
    const Tuning &tuning;
    /// Whether agents use reciprocal avoidance rather than legacy steering.
    bool reciprocal_avoidance;
    BodyStore &bodies;
    const TerrainStreamer &terrain;
    std::span<Agent> agents;
    PlayerWalker &walker;
    /// Where the steering records its forces and aids; begun before the tick.
    SteeringRecord &record;
    /// The pipeline's passing system, whose plans the showcase's new goals end before the
    /// agents' navigation, and whose events of the last tick the ShowcaseRunner clears.
    PassingAdapter &passing;
    /// The settings and the snapshot of the moving bodies; PrepareTick fills it.
    TickSnapshot snapshot{};
    /// Per agent (an index into `agents`): the point its steering heads for in this tick.
    /// NavigateAgents fills it, passing may replace some, SteerAgents reads it.
    std::vector<kinetra::Vec2> targets{};
    /// Per agent (an index into `agents`): the velocity that holds its formation slot (#247, step
    /// 12, Showcase::tracking_velocity()), which its reciprocal avoidance prefers instead of
    /// seeking its target; none for an agent without one. ShowcaseRunner fills it, SteerAgents
    /// reads it; empty when no agent tracks a slot.
    std::vector<std::optional<kinetra::Vec2>> slot_velocities{};
    /// Every body SteerAgents and SteerPlayer steered, with its target; with the snapshot
    /// what the steering read.
    std::vector<SteeredBody> steered{};
    /// Awake agents whose avoidance could not meet every constraint in this tick; SteerAgents
    /// counts them.
    std::size_t avoidance_limited{};
    /// Spans of the routes planned in this tick that smoothing sent back to the unsmoothed
    /// path (#247); zero with smoothing off. NavigateAgents and SteerPlayer count them.
    int smoothing_fallbacks{};
    /// Routes planned in this tick (#247, step 11); NavigateAgents and SteerPlayer count them.
    int route_plans{};
    /// The simulation's flow fields, which NavigateAgents updates while the tuning's paths
    /// turn them on; none in a context without them, whose agents plan routes.
    FlowFields *flow_fields{};
    /// Flow fields built in this tick.
    std::size_t field_builds{};
};

// The systems of a simulation tick that keep no state of their own, in the order Simulation's tick
// pipeline runs them. Each is one part of the tick on a TickContext. The pipeline's two
// systems with state have their own headers: ShowcaseRunner (first) and PassingAdapter
// (between NavigateAgents and SteerAgents).

/// The steering settings from the tuning, and the snapshot of the moving bodies with their
/// neighbor index; sleeping agents enter it as fixed, still bodies. Then the awake agents' and
/// the player's bodies lose their acceleration and turn, which SteerAgents and SteerPlayer set
/// again, so a steering system switched off leaves its bodies coasting.
struct PrepareTick {
    void run(TickContext &tick);
};
/// Each awake agent advances along its navigation and sets its target, and its body is awake
/// in the world; each sleeping agent's body sleeps in the world (kinetra::World::sleep).
struct NavigateAgents {
    void run(TickContext &tick);
};
/// Each awake agent's acceleration toward its target among the snapshot's neighbors, around
/// nearby terrain when it has no route or holds, and its turn toward its travel.
struct SteerAgents {
    void run(TickContext &tick);
};
/// The player's acceleration and turn from its input, or from its walk's route, which input
/// ends.
struct SteerPlayer {
    void run(TickContext &tick);
};
/// Physics advances one tick. The world takes the sleeping agents' bodies as fixed ones and
/// leaves every field of them as it was, so gravity, impulses and timers cannot advance them.
struct StepWorld {
    /// Steps the world by `tick.dt`, then lets every awake agent arrive at the state after the
    /// step (Agent::arrive()), before the next tick's script can command again.
    void run(TickContext &tick);
};

/// The replay of a tick's steering, which kinetra::RefillDiagnostics runs when the record's
/// choice changed since its fill (Simulation::refill_record()). Its context is a tick's that
/// holds what a kept tick's steering read (SteeringInputs: the tick's length, the avoidance
/// model, the snapshot and the steered bodies), with `bodies` and `terrain` as in that tick
/// but for the bodies' motion; streaming changes them and so forgets the record.
///
/// run() steers every steered body that the record, begun again for that tick's movers,
/// diagnoses under its choice now, and records its forces and aids: bit for bit what that
/// tick would have recorded under that choice. It changes no body and counts no limited
/// agent.
struct ReplaySteering {
    /// The record the replay fills: the context's.
    SteeringRecord &record(TickContext &tick) const { return tick.record; }
    void run(TickContext &tick) const;
};

} // namespace demo
