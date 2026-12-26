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

struct TickSnapshot {
    kinetra::Steering steering;
    kinetra::AvoidanceSettings avoidance;
    std::vector<kinetra::Body> bodies;
    std::vector<bool> cooperative;
    kinetra::SpatialGrid neighbors{4};
    float largest_radius{};
    float largest_speed{};
    float guarantee_reach{};
    float separation_radius{}, separation_weight{};
};

struct SteeredBody {
    std::size_t mover{};
    kinetra::Vec2 target{};
    bool avoids_terrain{};
    bool terrain_hard_only{};
    std::optional<kinetra::Vec2> velocity{};
};

struct SteeringInputs {
    float dt{};
    bool reciprocal_avoidance{};
    TickSnapshot snapshot;
    std::vector<SteeredBody> steered;
};

struct TickContext {
    float dt;
    float length_scale{1};
    const PlayerControl &control;
    const Tuning &tuning;
    bool reciprocal_avoidance;
    BodyStore &bodies;
    const TerrainStreamer &terrain;
    std::span<Agent> agents;
    PlayerWalker &walker;
    SteeringRecord &record;
    PassingAdapter &passing;
    TickSnapshot snapshot{};
    std::vector<kinetra::Vec2> targets{};
    std::vector<std::optional<kinetra::Vec2>> slot_velocities{};
    std::vector<SteeredBody> steered{};
    std::size_t avoidance_limited{};
    int smoothing_fallbacks{};
    int route_plans{}, route_searches{};
    FlowFields *flow_fields{};
    std::size_t field_builds{};
};

struct PrepareTick {
    void run(TickContext &tick);
};
struct NavigateAgents {
    void run(TickContext &tick);
};
struct SteerAgents {
    void run(TickContext &tick);
};
struct SteerPlayer {
    void run(TickContext &tick);
};
struct StepWorld {
    void run(TickContext &tick);
};

struct ReplaySteering {
    SteeringRecord &record(TickContext &tick) const { return tick.record; }
    void run(TickContext &tick) const;
};

}
