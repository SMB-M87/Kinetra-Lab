#pragma once

#include "demo/input/player_control.h"
#include "demo/scenario.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/motion_aids.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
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

/// Application-owned population, routes and terrain, on a world whose bodies are named by
/// stable handles.
///
/// Distances are world units, times simulated seconds. The world (a BodyStore) holds the
/// movers (agents, the player and six passive props) and the loaded terrain (a
/// TerrainStreamer's), each named by its kinetra::BodyHandle; every agent's body is a mover
/// other than the player. Streaming removes evicted movers and terrain from the world and
/// inserts new ones, so no handle but a removed body's changes. The agents are a Population,
/// the player's walk a PlayerWalker, the selected agent a Selection; the simulation orders
/// them with passing and the showcase.
/// A tick's showcase, steering, passing and physics run as systems on a kinetra::Pipeline
/// (tick.h), which record what the steering did in a SteeringRecord; refill_record() fills it
/// again from the kept inputs when the choice changes between ticks. Its first system, a
/// ShowcaseRunner, holds the showcase; its passing system, a PassingAdapter, holds the
/// passing plans, which name movers by mover index and which the simulation ends before
/// eviction changes those.
/// stream() keeps the terrain, the population and the navigation around the player in
/// Terrain. Authored layouts hold a fixed obstacle and agent set. update() runs one fixed
/// tick. Callers read the parts through const views (bodies(), population(), ...) and change
/// them only through the commands, which keep their order. A value type: a copy is an
/// independent simulation.
class Simulation {
  public:
    /// One fixed tick as a kinetra::Pipeline: the showcase, the snapshot, the agents'
    /// navigation, passing, the agents' and the player's steering, and physics. Every system
    /// is on unless the debug menu's SYSTEMS rows switch one off (tick_systems): every
    /// recorded result is a run of all of them.
    using TickPipeline = kinetra::Pipeline<TickContext, ShowcaseRunner, PrepareTick, NavigateAgents,
                                           PassingAdapter, SteerAgents, SteerPlayer, StepWorld>;

    /// Terrain starts with `count` agents (0 to 300) around the player at (0, -18), plus
    /// passive props. Its seeded terrain loads with the first stream(). Authored layouts
    /// start with their own bodies. Throws std::invalid_argument for a count outside the
    /// range or an unknown scenario, and std::runtime_error when an agent cannot spawn.
    ///
    /// `length_scale` is world units per unit of the simulation's own lengths: the world's
    /// broad-phase cell and contact tolerances, the navigation's resolution and radius, the
    /// arrival distances, the route lookahead and passing geometry, the steering's slow and
    /// stop radii, neighbor range and avoidance tolerances, and the speeds among them. Bodies,
    /// goals, areas, gravity and `tuning()` are the caller's to scale; the authored layouts
    /// and the generated terrain are not scaled. An arranged scene (arrange()) scaled by a
    /// power of two, with this scale and the tuning scaled alike, runs bit for bit scaled
    /// (#243). Throws std::invalid_argument unless it is finite and positive.
    explicit Simulation(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain,
                        float length_scale = 1);
    /// A scene file's world (#502): the authored field, as the built-in scenes have it, with
    /// `layout` inside it, shown as `name`; a roam script draws its points from `seed`.
    /// scenario() is none. `length_scale` as above. Throws std::invalid_argument, before
    /// anything is built, when the script's stops or slots are not one per agent and for what
    /// the Showcase's factory throws for the script; a layout that demo::read_scene() reads
    /// without problems never throws.
    Simulation(const SceneLayout &layout, std::uint32_t seed, std::string name, float length_scale = 1);

    /// Writes the whole simulation to `out` as state text (kinetra/simulation/state_text.h):
    /// a version line, the rules it was built with, the settings and every part's state, so
    /// that restored() builds one that goes on tick for tick as this one would. Not written:
    /// what the last tick recorded for the debug views (steering_record(), refill_record()),
    /// which the next tick fills again, and the caches that follow from the rest (the
    /// navigation, the terrain's chunks and index, the flow fields' distances).
    void store(std::ostream &out) const;
    /// The simulation store() wrote. Throws std::runtime_error for anything that is not such a
    /// state, of another version, or whose parts do not agree.
    static Simulation restored(std::istream &in);
    /// One number for the state that decides how the simulation goes on
    /// (kinetra::Fingerprinted): every body of the world, the agents' goals and activities and
    /// the player's walk.
    std::uint64_t fingerprint() const;

    // Views of the parts, each with the part's own queries. A reference stays valid as long
    // as the simulation, what it returns until the next stream(), arrange() or update().

    /// The world: the movers (agents, the player and the props) and the loaded terrain; the
    /// movers in mover order and the player's handle.
    const BodyStore &bodies() const { return bodies_; }
    /// The terrain chunks that physics uses around the player, the terrain sampled around a
    /// ghost camera for drawing, and the route planner over the area around the player's
    /// active view.
    const TerrainStreamer &streamer() const { return streamer_; }
    /// The agents, at most Population::maximum_agents, and the chunks they spawned in.
    const Population &population() const { return population_; }
    /// The player's walk: its route and its goal.
    const PlayerWalker &walker() const { return walker_; }
    /// The selected agent, by its home.
    const Selection &selection() const { return selection_; }
    /// What the steering recorded in the last tick: the forces while record_forces() is on,
    /// and the motion aids of the bodies record_aids() chose, of the selected agent under
    /// kinetra::AidedBodies::selected.
    const SteeringRecord &record() const { return record_; }
    /// Awake agents whose avoidance could not meet every constraint in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// Spans of every route planned since the simulation began that path smoothing sent back
    /// to the unsmoothed path (#247, kinetra::SmoothedPath::fallbacks); zero with smoothing off.
    std::uint64_t smoothing_fallbacks() const { return smoothing_fallbacks_; }
    /// Routes planned since the simulation began, by the agents and the player's walk
    /// (Navigation::path()), and flow fields built (#247, step 11).
    std::uint64_t route_plans() const { return route_plans_; }
    std::uint64_t field_builds() const { return field_builds_; }
    /// The flow fields kept while the tuning's paths turn them on.
    const FlowFields &flow_fields() const { return flow_fields_; }
    /// Passing: whether it is on (off by default), the active plans and the events of the
    /// last tick; mover indices are indices into bodies().movers().
    const PassingAdapter &passing() const { return passing_adapter(); }
    /// The script that moves the agents of a showcase scenario; none in Terrain and Gravity.
    const ShowcaseRunner &showcase() const { return showcase_runner(); }
    /// The systems of a tick, for the debug menu's SYSTEMS rows and tests. Switching one off
    /// is a debug function (kinetra::Pipeline): every system is on in a new simulation, and a
    /// result recorded with one off is not a result of the Demo.
    TickPipeline &tick_pipeline() { return tick_; }
    const TickPipeline &tick_pipeline() const { return tick_; }

    /// The built-in scene selected at construction; none for a scene file's layout. Authored
    /// layouts keep their original bodies.
    std::optional<Scenario> scenario() const { return scenario_; }
    /// The scene's name as the screen shows it: the built-in's label (scenario_label()) or the
    /// scene file's name.
    const std::string &name() const { return name_; }
    /// The field of every authored scene and scene file, in world units: their navigation and
    /// teleport limits, inside the frame walls.
    static constexpr kinetra::Aabb scenario_area{{-22, -14}, {22, 14}};
    /// Where the simulation's origin lies in the world: the corner of a terrain chunk. Every
    /// position the simulation holds, takes and gives (bodies, goals, routes, homes, areas,
    /// the camera's view) is relative to it, a world position minus origin(); only the
    /// terrain's chunks (streamer().terrain(), streamer().preview()) are in world
    /// coordinates. It starts at the world's origin, zero; arrange() moves it to its layout,
    /// and stream() in Terrain when the player is more than rebase_chunks chunks from it on an
    /// axis (#244, D8).
    kinetra::Vec2 origin() const { return streamer_.origin(); }
    /// Handle of the selected agent's body, if one is selected.
    std::optional<kinetra::BodyHandle> selected_body() const;
    /// Whether the camera follows the player: false for a ghost camera and for a camera locked
    /// on an agent, while terrain beyond the player's is sampled for drawing.
    bool following() const { return following_; }
    /// The world area the camera saw at the last stream().
    kinetra::Aabb view() const { return view_; }
    /// Whether agents use reciprocal avoidance (the default) rather than legacy steering.
    bool reciprocal_avoidance() const { return reciprocal_avoidance_; }
    /// Motion and wander values that update() reads on every tick; a debug menu may change
    /// them between ticks. update() throws for values that validate() rejects.
    Tuning &tuning() { return tuning_; }
    /// Read-only access to the motion and wander values.
    const Tuning &tuning() const { return tuning_; }

    /// Makes the camera follow the player, or leaves it free for a ghost camera.
    void set_following(bool following) { following_ = following; }
    /// Records the steering forces from the next tick on, for a view that draws them; off, a
    /// tick computes none and record().forces() returns null.
    void record_forces(bool record) { record_.record_forces(record); }
    /// Records the motion aids of `bodies` from the next tick on, for a view that draws them;
    /// kinetra::AidedBodies::none computes none and record().aids() returns null. Recording
    /// changes no motion.
    void record_aids(kinetra::AidedBodies bodies) { record_.record_aids(bodies); }
    /// The refill step of a frame, after its ticks, also in a frame without one: selects the
    /// selected agent in record() and runs kinetra::RefillDiagnostics with ReplaySteering on
    /// what the steering of the last tick read. When the forces, the aided bodies or the
    /// selected agent chosen now differ from those record() was filled for, it fills it again:
    /// the same values that tick would have recorded under this choice. So a paused
    /// simulation, which runs no tick, shows the aids of a newly selected agent and the
    /// layers turned on. Changes no motion. After streaming changed the movers, until the next
    /// tick, nothing is recorded.
    void refill_record();
    /// Chooses reciprocal avoidance or legacy steering for the next ticks.
    void set_reciprocal_avoidance(bool reciprocal) { reciprocal_avoidance_ = reciprocal; }
    /// Turns passing on or off for the next ticks. Turning it off ends every plan, and its
    /// participants plan their routes again.
    void set_passing(bool passing);
    /// Sets the world's gravity in world units per second squared; streaming keeps it.
    void set_gravity(kinetra::Vec2 gravity) { bodies_.set_gravity(gravity); }
    /// Forgets the selected agent.
    void clear_selection() { selection_.clear(); }

    /// A moving body, to place it: the player, a prop or an agent's body. A handle that names
    /// terrain or no body throws std::out_of_range. The reference is valid until the next
    /// stream() or arrange().
    kinetra::Body &moving_body(kinetra::BodyHandle body) { return bodies_.moving_body(body); }

    /// Replaces the world with a hand-built layout, for tests and tools that need exact
    /// geometry: `movers` become the movers in this order (bodies().movers() holds their new
    /// handles), the one at index `player` the player, and `obstacles` follow them in the
    /// world as the loaded terrain, which the navigation over `navigation_area` plans around
    /// and agents without a route avoid. Every earlier handle names no body from then on; each
    /// agent drives the new mover at its old body's mover index. Gravity, agents and tuning
    /// stay; the player's goal and route are dropped and agent routes replanned.
    ///
    /// The layout is in world coordinates. origin() becomes the corner of the chunk that holds
    /// the center of `navigation_area`, and the layout is simulated relative to it: a layout
    /// moved by whole chunks runs bit for bit as the unmoved one, in the simulation's own
    /// coordinates. When the origin moves, the points the kept agents and the selection hold
    /// move with it, so they stay where they were in the world, each rounded once as the
    /// float it becomes, and a running showcase, whose points do not, is removed.
    ///
    /// Throws std::invalid_argument, before changing anything, when `player` is not an
    /// index into `movers`, or an agent's mover index is not an index into `movers` or is the
    /// player's. Throws what Navigation::rebuild throws for an invalid `navigation_area`. A
    /// later stream() that loads terrain replaces the layout with streamed terrain.
    void arrange(std::vector<kinetra::Body> movers, std::size_t player, std::vector<kinetra::Body> obstacles,
                 kinetra::Aabb navigation_area);
    /// Replaces the agents with new awake ones on the movers `bodies`, each with its home at
    /// its body's position and its random sequence from `seed`, for tests and tools after
    /// arrange(). Removes the showcase. Throws std::invalid_argument, before changing
    /// anything, when a handle names no mover, names the player or repeats.
    void place_agents(std::span<const kinetra::BodyHandle> bodies, std::uint32_t seed);
    /// Commands agent `index` (an index into population().agents()) to `destination`, as a click with the
    /// agent selected does. A showcase leaves an awake agent to the command until it holds
    /// there. Throws std::out_of_range for an index beyond population().agents().
    void command_agent(std::size_t index, kinetra::Vec2 destination);
    /// Lets `showcase` move the agents from the next tick on, for tests and tools after
    /// place_agents(); every agent then holds on arrival, and the first legs start at once.
    /// place_agents() removes the showcase. Throws std::invalid_argument, before changing
    /// anything, in Terrain, whose streaming adds and removes agents, and when the showcase
    /// expects another number of agents.
    void set_showcase(Showcase showcase);

    /// Chunks the player may be from the origin, on either axis, before stream() moves the
    /// origin to the player's chunk: 512 units, where a
    /// float steps by 1/32,768 of a unit, far below the contact slop.
    static constexpr int rebase_chunks = 16;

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
    ///
    /// In Terrain it first moves the origin to the
    /// player's chunk when the player is more than rebase_chunks chunks from it on an axis
    /// (a floating origin, #381): every position the simulation holds moves by the difference
    /// of the two corners, the terrain becomes its chunks' bodies in the new frame, the
    /// passing plans, routes and walks go on, and the terrain loads again, which plans every
    /// route again as a load does. The camera's view moves with it; the caller moves its
    /// camera by the same difference (origin() before and after).
    void stream(const kinetra::Camera2D &camera);

    /// Teleport only into free loaded space and discard previous navigation/momentum.
    /// Returns false, changing nothing, when `destination` is not finite, lies outside the
    /// view, or the player would overlap terrain or another body there.
    bool teleport(kinetra::Vec2 destination);

    /// Plans a route for the player to `destination`, or to the nearest reachable point
    /// when it is occupied. Returns false, leaving the player without a goal, when no route
    /// exists or `destination` is not finite. Player input and a teleport cancel the walk.
    ///
    /// The walk is a PlayerWalker: its goal is the end of this first route and stays there,
    /// the route is planned again every two seconds and after streaming, a plan that finds
    /// none drops the route, and the player arrives within 0.4 units of the goal after it
    /// steered in that tick.
    bool walk_to(kinetra::Vec2 destination);

    /// A click at `destination`: on an awake agent (within one unit) it selects it, or
    /// keeps it selected when clicked again; elsewhere it commands the selected agent there.
    /// Returns false when the click did neither, so the caller can walk the player.
    bool select_or_target(kinetra::Vec2 destination);

    /// Commands every awake agent to `destination`, as command_agent() does; the selection
    /// stays available.
    void target_agents(kinetra::Vec2 destination);

    /// Place the active camera on the player in Terrain and at the center in authored scenarios.
    void follow(kinetra::Camera2D &camera) const;

    /// Run the tick pipeline: advance the showcase, then apply active-agent steering and
    /// player intent for one fixed tick; sleeping agents remain collision obstacles and
    /// regain their exact state after physics.
    ///
    /// Reads `tuning` and throws std::invalid_argument, before anything moves, when
    /// validate() rejects it.
    void update(float dt, const PlayerControl &control);

  private:
    /// For restored(): the parts built with `length_scale` and `seed`, holding nothing yet.
    Simulation(float length_scale, std::uint32_t seed);

    /// World units per unit of the simulation's own lengths; before the parts built with it.
    float length_scale_;
    /// The world: the movers and the loaded terrain.
    BodyStore bodies_;
    /// The built-in scene; none for a scene file.
    std::optional<Scenario> scenario_;
    std::string name_;
    /// The terrain, the terrain bodies loaded into the world and the navigation over them.
    TerrainStreamer streamer_;
    Tuning tuning_;
    bool reciprocal_avoidance_{true};
    /// The forces and aids that the steering recorded in the last tick, which keeps that
    /// tick's movers for a refill: Demo keeps its inputs always, since it moves the tick's
    /// snapshot instead of copying it.
    SteeringRecord record_;
    /// Awake agents whose avoidance met its limit in the last tick.
    std::size_t avoidance_limited_{};
    std::uint64_t smoothing_fallbacks_{};
    std::uint64_t route_plans_{}, field_builds_{};
    FlowFields flow_fields_;
    /// What the steering of the last tick read, for refill_record(); empty after streaming or
    /// an arrangement changed the movers.
    SteeringInputs steering_inputs_;
    /// The step that fills record_ again from steering_inputs_ (refill_record()).
    kinetra::RefillDiagnostics<ReplaySteering> refill_;
    /// The player's walk to a clicked point.
    PlayerWalker walker_;
    /// The selected agent, by its home.
    Selection selection_;
    bool following_{true};
    kinetra::Aabb view_{};
    /// The agents and the chunks they spawned in.
    Population population_;

    /// Indices of the ShowcaseRunner and the PassingAdapter in TickPipeline.
    static constexpr std::size_t showcase_system = 0, passing_system = 3;
    /// The systems of a tick. Only the ShowcaseRunner and the PassingAdapter keep state
    /// between ticks: the showcase, and the passing plans and the events of the last tick.
    TickPipeline tick_;

    /// The first system of the tick pipeline, which holds the showcase.
    ShowcaseRunner &showcase_runner() { return tick_.system<showcase_system>(); }
    const ShowcaseRunner &showcase_runner() const { return tick_.system<showcase_system>(); }
    /// The passing system of the tick pipeline, which holds the passing plans.
    PassingAdapter &passing_adapter() { return tick_.system<passing_system>(); }
    const PassingAdapter &passing_adapter() const { return tick_.system<passing_system>(); }

    /// A tick's context of `dt` on the simulation's parts, with the player's input `control`
    /// and the avoidance model `reciprocal_avoidance`.
    TickContext tick_context(float dt, const PlayerControl &control, bool reciprocal_avoidance);
    /// Builds the frame of the authored field and `layout` inside it: its walls, the player at
    /// its start, an agent at each home and the showcase of its script, whose roam points come
    /// from `seed`.
    void arrange_layout(const SceneLayout &layout, std::uint32_t seed);
    /// Adds the player and the six passive props after the initial agents.
    void add_player_and_props();
    /// Removes the movers outside `retained`, except the player, and their agents, after
    /// ending every passing plan. Returns whether any was removed.
    bool evict_distant(kinetra::Aabb retained);
    /// Brings the terrain in the world to the chunks' bodies within `retained`, rebuilds the
    /// navigation around `active_view`, and invalidates routes.
    void load_terrain(kinetra::Aabb retained, kinetra::Aabb active_view);
    /// Moves every point the simulation keeps besides the world's bodies and the terrain by
    /// `offset`, the old origin minus the new: the agents, the walk, the selection, the
    /// passing plans and the camera's view; forgets the last tick's record.
    void translate_kept(kinetra::Vec2 offset);
    /// Moves the origin to the corner of chunk `origin` (stream()).
    void rebase(Terrain::Coordinate origin);
};

/// Every system of Simulation::TickPipeline, in tick order, with the label the debug menu's
/// SYSTEMS section and the `systems off` line give it. A system has a row when no later
/// system reads its output without a guard:
/// - SHOWCASE RUNNER: off, the script pauses and the agents keep their goals; it also clears
///   the last tick's passing events, which PassingAdapter clears itself while passing is off.
/// - PREPARE TICK has no row: passing and both steering systems index its snapshot by mover.
/// - NAVIGATE AGENTS has no row: passing and SteerAgents index the targets it fills per
///   agent, and it puts the dormant agents' bodies to sleep, which StepWorld must keep still.
/// - PASSING ADAPTER has no row: the PASSING setting (AGENTS) is its switch.
/// - STEER AGENTS, STEER PLAYER: off, their bodies coast; PrepareTick takes the last tick's
///   acceleration and turn off them, so StepWorld integrates none of a skipped steering.
/// - STEP WORLD: off, nothing moves.
inline constexpr std::array<kinetra::SystemSwitch, Simulation::TickPipeline::size> tick_systems{{
    {"SHOWCASE RUNNER", 0},
    {"PREPARE TICK", 1, false},
    {"NAVIGATE AGENTS", 2, false},
    {"PASSING ADAPTER", 3, false},
    {"STEER AGENTS", 4},
    {"STEER PLAYER", 5},
    {"STEP WORLD", 6},
}};
} // namespace demo
