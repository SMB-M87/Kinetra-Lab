#pragma once

#include "demo/input/player_control.h"
#include "demo/scenario.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/motion_aids.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
#include "demo/world/rule_runner.h"
#include "demo/world/scene_layout.h"
#include "demo/world/selection.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/terrain.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tick.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/pipeline.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>

#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace demo {

class Simulation {
  public:
    using TickPipeline = kinetra::Pipeline<TickContext, ShowcaseRunner, PrepareTick, NavigateAgents,
                                           PassingAdapter, SteerAgents, SteerPlayer, StepWorld>;

    explicit Simulation(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain,
                        float length_scale = 1, const GeometrySettings &geometry = {});
    Simulation(const SceneLayout &layout, std::uint32_t seed, std::string name, float length_scale = 1);

    void store(std::ostream &out) const;
    static Simulation restored(std::istream &in);
    std::uint64_t fingerprint() const;

    const BodyStore &bodies() const { return bodies_; }
    const TerrainStreamer &streamer() const { return streamer_; }
    const Population &population() const { return population_; }
    const PlayerWalker &walker() const { return walker_; }
    const Selection &selection() const { return selection_; }
    const SteeringRecord &record() const { return record_; }
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    std::uint64_t smoothing_fallbacks() const { return smoothing_fallbacks_; }
    std::uint64_t route_plans() const { return route_plans_; }
    std::uint64_t route_searches() const { return route_searches_; }
    std::uint64_t field_builds() const { return field_builds_; }
    const FlowFields &flow_fields() const { return flow_fields_; }
    const PassingAdapter &passing() const { return passing_adapter(); }
    const ShowcaseRunner &showcase() const { return showcase_runner(); }
    const RuleRunner &rules() const { return rules_; }
    TickPipeline &tick_pipeline() { return tick_; }
    const TickPipeline &tick_pipeline() const { return tick_; }

    std::optional<Scenario> scenario() const { return scenario_; }
    const std::string &name() const { return name_; }
    static constexpr kinetra::Aabb scenario_area{{-22, -14}, {22, 14}};
    kinetra::Vec2 origin() const { return streamer_.origin(); }
    std::optional<kinetra::BodyHandle> selected_body() const;
    kinetra::Vec2 steering_point(const Agent &agent) const;
    bool following() const { return following_; }
    kinetra::Aabb view() const { return view_; }
    std::vector<kinetra::Body> unloaded_terrain() const;
    bool reciprocal_avoidance() const { return reciprocal_avoidance_; }
    Tuning &tuning() { return tuning_; }
    const Tuning &tuning() const { return tuning_; }

    void set_following(bool following) { following_ = following; }
    void record_forces(bool record) { record_.record_forces(record); }
    void record_aids(kinetra::AidedBodies bodies) { record_.record_aids(bodies); }
    void refill_record();
    void set_reciprocal_avoidance(bool reciprocal) { reciprocal_avoidance_ = reciprocal; }
    void set_passing(bool passing);
    void set_gravity(kinetra::Vec2 gravity) { bodies_.set_gravity(gravity); }
    void clear_selection() { selection_.clear(); }

    kinetra::Body &moving_body(kinetra::BodyHandle body) { return bodies_.moving_body(body); }

    void arrange(std::vector<kinetra::Body> movers, std::size_t player, std::vector<kinetra::Body> obstacles,
                 kinetra::Aabb navigation_area);
    void place_agents(std::span<const kinetra::BodyHandle> bodies, std::uint32_t seed);
    void command_agent(std::size_t index, kinetra::Vec2 destination);
    void set_showcase(Showcase showcase);

    static constexpr int rebase_chunks = 16;

    void stream(const kinetra::Camera2D &camera, std::optional<kinetra::Aabb> visible_floor = {});
    void see(kinetra::Aabb visible_floor);

    bool teleport(kinetra::Vec2 destination);

    bool walk_to(kinetra::Vec2 destination);

    bool select_or_target(kinetra::Vec2 destination);

    bool select(kinetra::BodyHandle body);

    void target_agents(kinetra::Vec2 destination);

    void follow(kinetra::Camera2D &camera) const;

    void update(float dt, const PlayerControl &control);

  private:
    Simulation(float length_scale, std::uint32_t seed);

    float length_scale_;
    BodyStore bodies_;
    std::optional<Scenario> scenario_;
    std::string name_;
    TerrainStreamer streamer_;
    Tuning tuning_;
    bool reciprocal_avoidance_{true};
    SteeringRecord record_;
    std::size_t avoidance_limited_{};
    std::uint64_t smoothing_fallbacks_{};
    std::uint64_t route_plans_{}, route_searches_{}, field_builds_{};
    FlowFields flow_fields_;
    SteeringInputs steering_inputs_;
    kinetra::RefillDiagnostics<ReplaySteering> refill_;
    PlayerWalker walker_;
    Selection selection_;
    bool following_{true};
    kinetra::Aabb view_{};
    Population population_;
    RuleRunner rules_;

    static constexpr std::size_t showcase_system = 0, passing_system = 3;
    TickPipeline tick_;

    ShowcaseRunner &showcase_runner() { return tick_.system<showcase_system>(); }
    const ShowcaseRunner &showcase_runner() const { return tick_.system<showcase_system>(); }
    PassingAdapter &passing_adapter() { return tick_.system<passing_system>(); }
    const PassingAdapter &passing_adapter() const { return tick_.system<passing_system>(); }

    TickContext tick_context(float dt, const PlayerControl &control, bool reciprocal_avoidance);
    void arrange_layout(const SceneLayout &layout, std::uint32_t seed);
    void add_player_and_props();
    bool evict_distant(kinetra::Aabb retained);
    void load_terrain(kinetra::Aabb retained, kinetra::Aabb active_view);
    void translate_kept(kinetra::Vec2 offset);
    void rebase(Terrain::Coordinate origin);
};

inline constexpr std::array<kinetra::SystemSwitch, Simulation::TickPipeline::size> tick_systems{{
    {"SHOWCASE RUNNER", 0},
    {"PREPARE TICK", 1, false},
    {"NAVIGATE AGENTS", 2, false},
    {"PASSING ADAPTER", 3, false},
    {"STEER AGENTS", 4},
    {"STEER PLAYER", 5},
    {"STEP WORLD", 6},
}};
}
