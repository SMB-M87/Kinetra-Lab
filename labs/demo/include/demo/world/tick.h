#pragma once

#include "demo/input/player_control.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/player_walker.h"
#include "demo/world/steering_record.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/steering.h>

#include <cstddef>
#include <span>
#include <utility>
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
    /// The snapshot's bounds, for neighbor queries.
    kinetra::SpatialGrid neighbors{4};
    /// Largest bounding radius and speed in the snapshot (the speed at least the top
    /// speed), which bound how far away a neighbor can still matter.
    float largest_radius{};
    float largest_speed{};
    /// Scratch space for the circles of one terrain body.
    std::vector<kinetra::Circle> terrain_circles;
};

/// What the systems of one simulation tick work on, and what they hand each other: made anew for
/// every tick by Simulation::update(). The references are the simulation's parts and must outlive the
/// run; distances are world units, times seconds.
struct TickContext {
    /// The tick's length.
    float dt;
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
    /// Where the steering records its forces, aids and limited agents; begun before the tick.
    SteeringRecord &record;
    /// The pipeline's passing system, whose plans the showcase's new goals end before the
    /// agents' navigation, and whose events of the last tick the ShowcaseRunner clears.
    PassingAdapter &passing;
    /// The settings and the snapshot of the moving bodies; PrepareTick fills it.
    TickSnapshot snapshot{};
    /// Per agent (an index into `agents`): the point its steering heads for in this tick.
    /// NavigateAgents fills it, passing may replace some, SteerAgents reads it.
    std::vector<kinetra::Vec2> targets{};
    /// The sleeping agents' bodies as they were before the tick: NavigateAgents fixes them
    /// for the tick, StepWorld restores them after physics.
    std::vector<std::pair<kinetra::BodyHandle, kinetra::Body>> sleeping{};
};

// The systems of a simulation tick that keep no state of their own, in the order Simulation's tick
// pipeline runs them. Each is one part of the tick on a TickContext. The pipeline's two
// systems with state have their own headers: ShowcaseRunner (first) and PassingAdapter
// (between NavigateAgents and SteerAgents).

/// The steering settings from the tuning, and the snapshot of the moving bodies with their
/// neighbor index; sleeping agents enter it as fixed, still bodies.
struct PrepareTick {
    void run(TickContext &tick);
};
/// Each awake agent advances along its navigation and sets its target; each sleeping agent
/// is fixed for the tick and remembered as it was.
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
/// Physics advances one tick, and the sleeping agents regain their exact state, so gravity,
/// impulses and timers cannot advance them.
struct StepWorld {
    void run(TickContext &tick);
};

} // namespace demo
