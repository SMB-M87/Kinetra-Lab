#pragma once

#include "demo/input/player_control.h"
#include "demo/scenario.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/motion_aids.h"
#include "demo/world/showcase.h"
#include "demo/world/terrain.h"
#include "demo/world/tuning.h"
#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/view/camera.h>

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace demo {

/// Application-owned population, routes and terrain. Eviction remaps body indices.
///
/// Distances are world units, times simulated seconds. The world holds the moving bodies
/// first (body ids below moving_body_count(): agents, the player and six passive props),
/// then the loaded terrain; every agent's body id is a moving body other than the player.
/// stream() keeps the terrain, the population and the navigation around the player in
/// Terrain. Authored layouts hold a fixed obstacle and agent set. update() runs one fixed
/// tick. A value type: a copy is an independent scene.
class Scene {
  public:
    /// Largest population; streaming spawns no agent beyond it.
    static constexpr std::size_t maximum_agents = 1200;

    /// Terrain starts with `count` agents (0 to 300) around the player at (0, -18), plus
    /// passive props. Its seeded terrain loads with the first stream(). Authored layouts
    /// start with their own bodies. Throws std::invalid_argument for a count outside the
    /// range or an unknown scenario, and std::runtime_error when an agent cannot spawn.
    explicit Scene(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain);

    /// The layout selected at construction. Authored layouts keep their original bodies.
    Scenario scenario() const { return scenario_; }

    /// The physics world: the moving bodies first (agents, player, props), then the loaded
    /// terrain. Streaming may renumber bodies.
    const kinetra::World &world() const { return bodies_.world(); }
    /// The terrain chunks that physics uses, around the player.
    const Terrain &terrain() const { return terrain_; }
    /// Terrain sampled around a ghost camera, for drawing only.
    const Terrain &preview() const { return preview_; }
    /// The route planner over the area around the player's active view.
    const kinetra::Navigation &navigation() const { return navigation_; }
    /// Read-only population view. Streaming may invalidate references and remap body IDs.
    std::span<const Agent> agents() const { return agents_; }
    /// Number of moving bodies, which occupy world body ids 0 up to this count.
    std::size_t moving_body_count() const { return bodies_.moving_count(); }
    /// World body id of the player.
    std::size_t player() const { return bodies_.player(); }
    /// Waypoints of the player's route; empty while the player has no goal.
    std::span<const kinetra::Vec2> player_path() const { return player_walk_.route(); }
    /// Where the player walks to, if anywhere.
    std::optional<kinetra::Vec2> player_goal() const { return player_walk_.goal(); }
    /// Home of the selected agent, which identifies it across renumbering.
    std::optional<kinetra::Vec2> selected_agent() const { return selected_agent_; }
    /// World body id of the selected agent, if one is selected.
    std::optional<std::size_t> selected_body() const;
    /// Whether the camera follows the player: false for a ghost camera and for a camera locked
    /// on an agent, while terrain beyond the player's is sampled for drawing.
    bool following() const { return following_; }
    /// The world area the camera saw at the last stream().
    kinetra::Aabb view() const { return view_; }
    /// Whether agents use reciprocal avoidance (the default) rather than legacy steering.
    bool reciprocal_avoidance() const { return reciprocal_avoidance_; }
    /// Whether ticks record the steering forces of every steered body (record_forces()).
    bool records_forces() const { return records_forces_; }
    /// The parts of the steering that set body `id`'s acceleration in the last tick, while
    /// forces are recorded. Legacy steering: kinetra::steer_forces(). Reciprocal avoidance:
    /// `seek` is the acceleration avoid_collisions() chooses with no neighbor, `avoidance` the
    /// result less `seek`, `separation` zero. Null for a body that was not steered (asleep, a
    /// prop, the player under manual control), while nothing is recorded, and until the next
    /// tick after the bodies were renumbered.
    const kinetra::SteerForces *forces(std::size_t id) const {
        return id < forces_.size() && forces_[id] ? &*forces_[id] : nullptr;
    }
    /// For which bodies ticks record the motion aids (record_aids()).
    AidedBodies aided_bodies() const { return aided_; }
    /// What body `id`'s steering took into account in the last tick, while it is aided: the
    /// selected agent, or every steered body. Null for a body that was not steered or not
    /// aided, while nothing is recorded, and until the next tick after the bodies were
    /// renumbered.
    const MotionAids *aids(std::size_t id) const {
        return id < aids_.size() && aids_[id] ? &*aids_[id] : nullptr;
    }
    /// Awake agents whose avoidance could not meet every constraint in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// Whether agents on commanded travel pass each other head-on in agreed side lanes
    /// (kinetra::PassingCoordinator). Off by default.
    bool passing() const { return passing_; }
    /// The active passing plans; mover indices are world body ids.
    std::vector<kinetra::PassingPlanState> passing_plans() const { return passing_coordinator_.plans(); }
    /// What happened to passing plans in the last tick, in order; mover indices are world
    /// body ids of that tick.
    std::span<const kinetra::PassingEvent> passing_events() const { return passing_events_; }
    /// The script that moves the agents of a showcase scenario; none in Terrain and Gravity.
    const std::optional<Showcase> &showcase() const { return showcase_; }
    /// Motion and wander values that update() reads on every tick; a debug menu may change
    /// them between ticks. update() throws for values that validate() rejects.
    Tuning &tuning() { return tuning_; }
    /// Read-only access to the motion and wander values.
    const Tuning &tuning() const { return tuning_; }

    /// Makes the camera follow the player, or leaves it free for a ghost camera.
    void set_following(bool following) { following_ = following; }
    /// Records the steering forces from the next tick on, for a view that draws them; off, a
    /// tick computes none and forces() returns null.
    void record_forces(bool record);
    /// Records the motion aids of `bodies` from the next tick on, for a view that draws them;
    /// AidedBodies::none computes none and aids() returns null. Recording changes no motion.
    void record_aids(AidedBodies bodies);
    /// Chooses reciprocal avoidance or legacy steering for the next ticks.
    void set_reciprocal_avoidance(bool reciprocal) { reciprocal_avoidance_ = reciprocal; }
    /// Turns passing on or off for the next ticks. Turning it off ends every plan, and its
    /// participants plan their routes again.
    void set_passing(bool passing);
    /// Sets the world's gravity in world units per second squared; streaming keeps it.
    void set_gravity(kinetra::Vec2 gravity) { bodies_.set_gravity(gravity); }
    /// Forgets the selected agent.
    void clear_selection() { selected_agent_.reset(); }

    /// A moving body, to place it: the player, a prop or an agent's body. Ids at or above
    /// moving_body_count() name terrain and throw std::out_of_range. The reference is valid
    /// until the next stream() or arrange().
    kinetra::Body &moving_body(std::size_t id) { return bodies_.moving_body(id); }

    /// Replaces the world with a hand-built layout, for tests and tools that need exact
    /// geometry: `movers` become body ids 0 to `movers.size()`, `player` is one of them, and
    /// `obstacles` follow as the loaded terrain, which the navigation over
    /// `navigation_area` plans around and agents without a route avoid. Gravity, agents and
    /// tuning stay; the player's goal and route are dropped and agent routes replanned.
    ///
    /// Throws std::invalid_argument, before changing anything, when `player` is not an
    /// index into `movers`, or an agent's body id is not an index into `movers` or is the
    /// player. Throws what Navigation::rebuild throws for an invalid `navigation_area`. A
    /// later stream() that loads terrain replaces the layout with streamed terrain.
    void arrange(std::vector<kinetra::Body> movers, std::size_t player, std::vector<kinetra::Body> obstacles,
                 kinetra::Aabb navigation_area);
    /// Replaces the agents with new awake ones on the moving bodies `bodies`, each with its
    /// home at its body's position and its random sequence from `seed`, for tests and tools
    /// after arrange(). Removes the showcase. Throws std::invalid_argument, before changing anything, when an
    /// id is not a moving body, is the player or repeats.
    void place_agents(std::span<const std::size_t> bodies, std::uint32_t seed);
    /// Commands agent `index` (an index into agents()) to `destination`, as a click with the
    /// agent selected does. A showcase leaves an awake agent to the command until it holds
    /// there. Throws std::out_of_range for an index beyond agents().
    void command_agent(std::size_t index, kinetra::Vec2 destination);
    /// Lets `showcase` move the agents from the next tick on, for tests and tools after
    /// place_agents(); every agent then holds on arrival, and the first legs start at once.
    /// place_agents() removes the showcase. Throws std::invalid_argument, before changing
    /// anything, in Terrain, whose streaming adds and removes agents, and when the showcase
    /// expects another number of agents.
    void set_showcase(Showcase showcase);

    /// Update the camera view in every scenario. Terrain retains player-centered terrain
    /// and populates newly active chunks once. The population
    /// is capped; distant agents are evicted and revisits can repopulate chunks.
    ///
    /// The areas scale with the camera's viewport, not with its zoom or position: physics
    /// terrain and the agents it keeps lie within 1.25 times the view at the widest debug
    /// zoom (5 pixels per unit), agents wake within 1.75 times the view at the widest
    /// normal zoom (17), and navigation covers that waking area plus 24 units. The view
    /// itself only decides what the ghost preview samples. Throws what
    /// Camera2D::validate() or Terrain::update() throws.
    void stream(const kinetra::Camera2D &camera);

    /// Teleport only into free loaded space and discard previous navigation/momentum.
    /// Returns false, changing nothing, when `destination` is not finite, lies outside the
    /// view, or the player would overlap terrain or another body there.
    bool teleport(kinetra::Vec2 destination);

    /// Plans a route for the player to `destination`, or to the nearest reachable point
    /// when it is occupied. Returns false, leaving the player without a goal, when no route
    /// exists or `destination` is not finite. Player input and a teleport cancel the walk.
    ///
    /// The walk is a kinetra::RouteFollower: its goal is the end of this first route and
    /// stays there, the route is planned again every two seconds and after streaming, a
    /// plan that finds none drops the route, and the player arrives within 0.4 units of the
    /// goal after it steered in that tick.
    bool walk_to(kinetra::Vec2 destination);

    /// A click at `destination`: on an awake agent (within one unit) it selects it, or
    /// keeps it selected when clicked again; elsewhere it commands the selected agent there.
    /// Returns false when the click did neither, so the caller can walk the player.
    bool select_or_target(kinetra::Vec2 destination);

    /// Commands every awake agent to `destination`, as command_agent() does; the selection
    /// stays available.
    void target_agents(kinetra::Vec2 destination);

    /// Place the active camera on the player in Terrain and at the center in authored scenes.
    void follow(kinetra::Camera2D &camera) const;

    /// Advance the showcase, then apply player intent and active-agent steering for one
    /// fixed tick; sleeping agents remain collision obstacles and regain their exact state
    /// after physics.
    ///
    /// Reads `tuning` and throws std::invalid_argument, before anything moves, when
    /// validate() rejects it.
    void update(float dt, const PlayerControl &control);

  private:
    /// Whether local avoidance of one mover also looks at the terrain near it.
    enum class AvoidTerrain { no, yes };
    /// Distance in world units within which legacy steering looks for other movers.
    static constexpr float legacy_neighbor_range = 6;
    /// First avoidance id of terrain circles. Movers use their body index as id, and the
    /// world never holds this many bodies, so the two kinds cannot collide.
    static constexpr std::uint64_t terrain_avoidance_ids = std::uint64_t{1} << 32;

    /// Navigation and teleport limits for all authored scenes, in world units.
    static constexpr kinetra::Aabb scenario_area{{-22, -14}, {22, 14}};

    /// The world: the movers first, then the loaded terrain.
    BodyStore bodies_;
    Scenario scenario_;
    Terrain terrain_;
    Terrain preview_;
    kinetra::Navigation navigation_;
    Tuning tuning_;
    bool reciprocal_avoidance_{true};
    bool records_forces_{};
    /// Per body id of the last tick, while records_forces_: the steering parts of each body
    /// that was steered.
    std::vector<std::optional<kinetra::SteerForces>> forces_;
    AidedBodies aided_{AidedBodies::none};
    /// The body whose aids a tick records under AidedBodies::selected; set per tick.
    std::optional<std::size_t> aided_body_;
    /// Per body id of the last tick, while aided_ is not none: the aids of each aided body.
    std::vector<std::optional<MotionAids>> aids_;
    std::size_t avoidance_limited_{};
    bool passing_{};
    kinetra::PassingCoordinator passing_coordinator_;
    std::vector<kinetra::PassingEvent> passing_events_;
    /// The settings of the player's walk, as walk_to() describes them.
    static constexpr kinetra::RouteFollowerSettings player_walk_settings{2, 0.4f, kinetra::ReplanGoal::kept,
                                                                         kinetra::FailedReplan::drops_route};
    /// The player's walk to a clicked point; follows nothing otherwise.
    kinetra::RouteFollower player_walk_{player_walk_settings};
    std::optional<kinetra::Vec2> selected_agent_;
    bool following_{true};
    kinetra::Aabb view_{};
    std::vector<Agent> agents_;
    std::optional<Showcase> showcase_;
    std::set<Terrain::Coordinate> populated_;
    /// The terrain bodies that stream() last put into the world, and an index of their
    /// bounds for the agents that avoid terrain without a route. Index i is loaded_terrain_[i].
    std::vector<kinetra::Body> loaded_terrain_;
    kinetra::SpatialGrid terrain_index_{4};

    /// What every mover's steering in one tick shares; defined in scene.cpp.
    struct Tick;

    /// Places `count` agents at seeded free points around the player's start.
    void populate_initial(int count, std::uint32_t seed);
    /// Builds the fixed scene selected at construction.
    void arrange_scenario(std::uint32_t seed);
    /// Adds the player and the six passive props after the initial agents.
    void add_player_and_props();
    /// Removes the movers outside `retained`, except the player, and renumbers the rest.
    /// Returns whether any was removed; then the world holds only the movers.
    bool evict_distant(kinetra::Aabb retained);
    /// Replaces the world's bodies with `movers`, dropping the loaded terrain, and forgets
    /// the forces and aids recorded for the old body ids.
    void keep_only(std::span<const kinetra::Body> movers);
    /// Spawns agents once in each chunk that overlaps `active_view` for the first time.
    /// `terrain_dropped` says whether the world already holds only `movers`. Returns
    /// whether a chunk was populated; then the world holds only the movers.
    bool populate_chunks(kinetra::Aabb active_view, std::span<const kinetra::Body> movers,
                         bool terrain_dropped);
    /// Appends the terrain within `retained` to a world that holds only movers, rebuilds
    /// the terrain index and the navigation around `active_view`, and invalidates routes.
    void load_terrain(kinetra::Aabb retained, kinetra::Aabb active_view);
    /// The steering settings and the snapshot of the moving bodies for one tick.
    Tick prepare_tick() const;
    /// The acceleration that steers mover `id` toward `target` among the snapshot's
    /// neighbors, and around nearby terrain when `terrain_avoidance` says so.
    kinetra::Vec2 local_acceleration(std::size_t id, kinetra::Vec2 target, AvoidTerrain terrain_avoidance,
                                     float dt, Tick &tick);
    /// Sets the acceleration of every awake agent. Sleeping agents become fixed for the
    /// tick; returns their bodies as they were, to restore after physics.
    std::vector<std::pair<std::size_t, kinetra::Body>> steer_agents(float dt, Tick &tick);
    /// One passing step over the tick's snapshot: replaces the steering target in `targets`
    /// (one per agent) of every agent in a plan, and replans the routes of the agents whose
    /// plan ended.
    void coordinate_passing(float dt, const Tick &tick, std::vector<kinetra::Vec2> &targets);
    /// Plans the routes of the agents in `events`' ended plans again, from where they are.
    void replan_after(std::span<const kinetra::PassingEvent> events);
    /// Advances the showcase by `dt` seconds and ends the passing plans of the agents it
    /// commanded.
    void advance_showcase(float dt);
    /// Ends every passing plan and replans its participants' routes; called before body ids
    /// change.
    void end_passing();
    /// Sets the player's acceleration and turn from `control`, or from its route.
    void steer_player(float dt, const PlayerControl &control, Tick &tick);
    /// Reject overlapping spawn candidates, including the reserved player/passive area.
    bool spawn(kinetra::Vec2 position, const Terrain::Chunks &chunks);
};
} // namespace demo
