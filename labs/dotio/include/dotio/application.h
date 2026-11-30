#pragma once

#include "dotio/entities/physics_adapter.h"
#include "dotio/simulation.h"
#include "dotio/zoom.h"
#include "kinetra_lab/debug.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/inspector.h>
#include <kinetra/view/timing.h>
#include <kinetra/view/trail.h>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dotio {

/// `point` in legacy pixels (+Y down the screen) as Kinetra world units (25 pixels each, +Y
/// up). With from_world() the only place a vector changes between the two, which share a type.
inline kinetra::Vec2 to_world(kinetra::Vec2 point) {
    return {point.x / 25, -point.y / 25};
}
/// `point` in Kinetra world units as legacy pixels; the inverse of to_world().
inline kinetra::Vec2 from_world(kinetra::Vec2 point) {
    return {point.x * 25, -point.y * 25};
}

/// The colors of the debug layers that are drawn in one color, for their menu rows.
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 1, 0.3f}, collisions{0.6f, 0.8f, 1}, active_agents{1, 1, 0},
    hiding_hits{0, 1, 0};
/// The parts of FORCES: what the AI state applied pink, which is no state's color; the
/// approach to a passing target cyan; the push out of neighbors violet; the result of them
/// white, as in every lab.
inline constexpr kinetra::Color state_force{1, 0.4f, 0.9f}, passing_force{0.2f, 0.9f, 1},
    separation_force{0.6f, 0.35f, 1}, result_force{1, 1, 1};
/// The parts of AIDS, as in Demo where the colors allow: the passing partner orange, since
/// pink is STATE's; the wanted velocity teal, the trail light gray and the searched cells
/// pale amber.
inline constexpr kinetra::Color encounter{1, 0.55f, 0.1f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
} // namespace layer_color

/// Limits of the tuning rows, as {minimum, maximum, step, whether the step is a factor}.
/// They stay within what dotio::validate() accepts for the values they change.
namespace tuning_step {
inline constexpr kinetra::DebugStep movement{0.25f, dotio::max_movement_multiplier, 1.25f, true},
    fire_interval{0.2f, 4, 1.25f, true}, projectile_speed{4, 30, 1}, prediction{0, 1.5f, 0.05f},
    state_force{0, dotio::max_state_force, 0.05f}, spawn_rate{0, 8, 0.25f}, crowd_load{0, 2, 0.1f},
    spawn_spacing{100, 600, 25};
/// Limits of the whole-number rows: pursuit cycles, hits per enemy and the active limit.
inline constexpr int fewest_pursuit_cycles = 1, most_pursuit_cycles = 40, fewest_hits = 1, most_hits = 5,
                     smallest_spawn_limit = 0, largest_spawn_limit = 40;
} // namespace tuning_step

/// What the player asks for in one frame, in world units (Y up), mapped from input by the
/// presentation (read_commands) or written by a tool or test.
struct Commands {
    /// Movement direction of the player, or of the ghost camera in Ghost; at most unit length.
    kinetra::Vec2 direction{};
    /// Extra pan of the ghost camera; the session sets it to `direction`.
    kinetra::Vec2 camera_pan{};
    /// Simulation point the player aims at.
    kinetra::Vec2 aim{};
    /// Fire at `aim` this frame; ignored in Ghost.
    bool shoot{};
    /// In Debug Mode with Ghost on: move the player to `teleport_target` if it is clear.
    bool teleport{};
    /// Wheel steps of zoom this frame, positive zooms in; applied in Debug Mode only.
    float zoom_steps{};
    /// Simulation point a teleport goes to.
    kinetra::Vec2 teleport_target{};
};

/// Own the ported world at a stable address: enemies and state objects reference it.
/// Legacy movement uses 60-Hz frame units; AI decisions run at the original 20 Hz,
/// now sequentially on the main thread rather than racing the update/render loop.
class Application {
    std::unique_ptr<dotio::Simulation> simulation_ = std::make_unique<dotio::Simulation>();
    /// The ticks of each frame: the UPS, the pause and a single tick.
    kinetra::RunClock run_{double(real_time_ups)};
    int tick_{};
    /// moving_positions() before and after the last tick; presentation only.
    std::vector<std::optional<kinetra::Vec2>> before_tick_, after_tick_;
    /// Set by the SINGLE TICK row; the next advance() runs one tick of the paused world.
    bool step_requested_{};
    /// The selected pool slot and lifetime. A respawn in the same slot expires it.
    struct EnemySelection {
        std::size_t slot;
        std::uint64_t generation;
    };
    std::optional<EnemySelection> selected_enemy_;
    /// Ticks run since the start, for the trails' simulated time.
    std::uint64_t ticks_total_{};
    /// A trail of the AIDS layer, by the enemy's slot and lifetime, in legacy pixels with the
    /// world offset, so streaming does not move it.
    struct KeptTrail {
        EnemySelection enemy;
        kinetra::Trail trail{trail_seconds};
    };
    std::vector<KeptTrail> trails_;

    /// Marks the enemies whose aids the next updates record: the selected one, or with ALL
    /// BODIES every one, while AIDS shows.
    void mark_aided();
    /// Adds the drawn position of every aided enemy to its trail and forgets the others.
    void update_trails();

    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries);

    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries);

    void add_enemy_entries(std::vector<kinetra::DebugEntry> &entries);

    void add_spawning_entries(std::vector<kinetra::DebugEntry> &entries);

  public:
    bool paused{}, debug{}, ghost{};
    /// `vectors` is the row VELOCITY: the velocity arrow of every body.
    bool vectors{}, collisions{}, ai{}, forces{}, invulnerable{};
    /// The parts of FORCES that are drawn while it is on, each as its share of the enemy's
    /// steering limit: what the AI state applied in the last update; the approach to a passing
    /// target, which replaces the state's part; the push out of the neighbors the enemy
    /// touches; and the result, their sum.
    struct ForceParts {
        bool state{true}, passing{true}, separation{true}, result{true};
    } force_parts;
    /// The AIDS layer: for the selected enemy, or with `all_bodies` for every one, the
    /// partner of its planned pass, the velocity it wants as its share of the speed it can
    /// reach, its trail and the neighbor cells it searched for enemies to push out of.
    bool aids{};
    struct AidParts {
        bool encounter{true}, wanted{true}, trail{true}, sensing{true}, all_bodies{};
    } aid_parts;
    /// The inspector's check LOCKED, for the session: while it is on, the camera is centered
    /// on the selected enemy, unless the ghost camera is on (camera_target()).
    bool camera_locked{};
    /// How long a trail of the AIDS layer is, in simulated seconds.
    static constexpr double trail_seconds = 3;
    bool statistics{}, active_agents{}, frame_times{};
    /// Ticks per elapsed second, set by the debug menu's UPS row; real_time_ups is real time.
    std::uint64_t ups{real_time_ups};
    /// The most ticks the next advance() may run; a longer backlog is dropped. The session
    /// sets it from its kinetra::TickBudget.
    std::uint64_t tick_limit{default_tick_limit};
    /// The debug menu's FPS row; the session applies it to the runtime once per drawn frame.
    kinetra::FrameRateSetting frame_rate_setting;
    /// Which section and which list of the debug menu are open.
    kinetra::DebugFolds folds{"SIMULATION"};
    /// The debug menu's ZOOM row and the steps its buttons asked for.
    kinetra::ZoomControl zoom;
    /// Frames, fixed updates and AI decisions per second, for the statistics line.
    kinetra::RateCounter frame_rate, update_rate, decision_rate;
    /// The rows of the debug menu in display order: the headings SIMULATION, LAYERS, ENEMIES
    /// and SPAWNING, each followed by its rows while it is open, then, below a rule, ZOOM,
    /// GHOST CAMERA and RESET PARAMETERS. At most one section is open; SIMULATION is at the
    /// start. PATHS lists its four parts only while it is on. DIFFICULTY is the settings
    /// panel's, not a row here.
    ///
    /// The tuning rows change the world's balance (dotio::Simulation::settings) and its enemy
    /// tuning in place, within tuning_step; RESET PARAMETERS restores both and the UPS. The rows follow the
    /// contract of kinetra::DebugEntry: they refer to this application, which must outlive them.
    std::vector<kinetra::DebugEntry> debug_entries();
    /// The PATHS layer and its parts: [0] the layer, [1] WANDER, [2] PURSUE, [3] KAMIKAZE,
    /// [4] RECOVERY, and [5] the separate HIDING HITS layer.
    std::array<bool, 6> paths{};
    /// The player and every enemy, arrow and bolt slot, in a fixed order: the objects that
    /// move each tick and that drawing interpolates. Pointers stay valid as long as the world.
    std::vector<dotio::StaticObject *> moving_objects();
    /// Positions of moving_objects() including the world offset, so a streaming shift between
    /// two snapshots cancels out; empty for an inactive slot.
    std::vector<std::optional<kinetra::Vec2>> moving_positions();
    /// moving_positions() before and after the last tick, for drawing between them.
    const std::vector<std::optional<kinetra::Vec2>> &before_tick() const { return before_tick_; }
    const std::vector<std::optional<kinetra::Vec2>> &after_tick() const { return after_tick_; }
    /// Fraction of the next tick already accumulated, in [0, 1); one while paused, so a
    /// paused frame shows the exact state.
    double interpolation() const { return paused ? 1.0 : run_.interpolation(); }
    /// A world for `seed` at `difficulty`; the same seed and the same commands give the same run.
    explicit Application(std::uint32_t seed, dotio::Difficulty difficulty = dotio::Difficulty::medium) {
        simulation_->initialize(seed, difficulty);
    }

    struct AgentCounts {
        int loaded{}, active{};
    };
    /// Count resident live enemies, including frozen residents; unused pool slots are excluded.
    AgentCounts agent_counts() const;
    dotio::Simulation &simulation() { return *simulation_; }
    /// Select the nearest live enemy under a camera-world point, preserving the current selection on a miss.
    void select_enemy(kinetra::Vec2 point);
    /// Close the inspector and forget the selected enemy.
    void clear_selected_enemy() { selected_enemy_.reset(); }
    /// The live selection, borrowed until the next simulation update, or null if it expired.
    const Enemy *selected_enemy() const;
    /// The enemy the camera is centered on: the selected one while LOCKED is on and the ghost
    /// camera off; null otherwise, when the camera follows the player or the ghost.
    const Enemy *camera_target() const { return camera_locked && !ghost ? selected_enemy() : nullptr; }
    /// Where the enemy in pool slot `slot` was drawn in the last trail_seconds of simulated
    /// time, in legacy pixels with the world offset, while the AIDS layer keeps its trail; null
    /// for another slot. Valid until the next advance().
    const kinetra::Trail *trail(std::size_t slot) const {
        for (const auto &kept : trails_)
            if (kept.enemy.slot == slot)
                return &kept.trail;
        return nullptr;
    }
    /// Read the current selection's details without advancing the simulation.
    std::optional<kinetra::InspectorSnapshot> inspect_enemy() const;
    /// Snapshot of a particular slot and lifetime, or empty when it is absent.
    std::optional<kinetra::InspectorSnapshot> inspect_enemy(std::size_t slot, std::uint64_t generation) const;
    /// Simulated seconds per update in a running world, the same at every UPS.
    static constexpr double tick_seconds = 1.0 / 60;
    /// The UPS at which the world runs in real time.
    static constexpr std::uint64_t real_time_ups = 60;
    /// Speed of the ghost camera in screen pixels per second, so panning feels the same at
    /// every zoom.
    static constexpr float ghost_pan_pixels_per_second = 400;
    /// Most ticks a frame runs when nothing else limits it: the backlog cap of Dotio's clock
    /// before its UPS could be set.
    static constexpr std::uint64_t default_tick_limit = 8;
    /// Ticks the last advance() ran, for the session's tick budget; a single tick counts.
    std::uint64_t ticks_run() const { return run_.ticks(); }
    /// Reject destinations overlapping terrain, physical props or active enemies. `point` and
    /// `radius` are in legacy pixels of the resident window, not world units.
    bool teleport_clear(kinetra::Vec2 point, float radius);

    /// Throws std::invalid_argument, before anything changes, for a UPS of zero.
    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera);
};
} // namespace dotio
