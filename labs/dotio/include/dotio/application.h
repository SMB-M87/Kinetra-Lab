#pragma once

#include "dotio/debug/layers.h"
#include "dotio/debug/trails.h"
#include "dotio/frame/snapshots.h"
#include "dotio/frame/tick.h"
#include "dotio/navigation/explored.h"
#include "dotio/simulation.h"
#include "dotio/zoom.h"
#include "kinetra_lab/debug.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/inspector.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/timing.h>
#include <kinetra/view/trail.h>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio {

/// `point` in legacy pixels (+Y down the screen) as Kinetra world units (25 pixels each, +Y
/// up). With from_world() the only place a vector changes between the two, which share a type.
inline kinetra::Vec2 to_world(kinetra::Vec2 point) {
    return kinetra::flip_y(point) / 25;
}
/// `point` in Kinetra world units as legacy pixels; the inverse of to_world().
inline kinetra::Vec2 from_world(kinetra::Vec2 point) {
    return kinetra::flip_y(point) * 25;
}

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
    /// The ticks of each frame: the UPS times time_'s speed, the pause and a single tick.
    kinetra::RunClock run_{double(real_time_ups)};
    kinetra::TimeControl time_;
    /// The systems of one game tick, in their order; it counts the ticks to the enemies' next
    /// decision.
    GameTick tick_;
    /// moving_positions() before and after the last tick; presentation only.
    std::vector<std::optional<kinetra::Vec2>> before_tick_, after_tick_;
    /// The selected pool slot and lifetime. A respawn in the same slot expires it.
    struct EnemySelection {
        std::size_t slot;
        std::uint64_t generation;
    };
    std::optional<EnemySelection> selected_enemy_;
    /// Ticks run since the start, for the trails' simulated time.
    std::uint64_t ticks_total_{};
    /// The trails of the AIDS layer.
    AidTrails trails_{trail_seconds};
    /// Whether advance() times the enemies' decisions, the times of the last tick, and the
    /// slowest decision since they were switched on (time_decisions()).
    bool timing_decisions_{};
    kinetra::SystemTimes<GameTick::size> system_times_;
    double slowest_decision_{};

    /// The cells the player has seen in this life, and the reset_count() they belong to.
    ExploredMap explored_;
    std::uint64_t explored_life_{};

    /// Marks the enemies whose aids the next updates record: the selected one, or with ALL
    /// BODIES every one, while AIDS shows.
    void mark_aided();
    /// The world part of advance(): one frame of `commands` with `steps` ticks, on a camera
    /// already zoomed. What restored() runs again for each frame of the journal.
    void play(double elapsed, int steps, const Commands &commands, kinetra::Camera2D &camera, bool fresh);
    /// Starts the journal of store() over for a world of `seed` and `difficulty`, with the
    /// balance it has now.
    void start_journal(std::uint32_t seed, Difficulty difficulty) noexcept;
    /// Adds a frame of advance() to the journal.
    void journal_frame(double elapsed, int steps, const Commands &commands, const kinetra::Camera2D &camera);
    /// Adds to the journal each setting of the world that changed since the journal last
    /// named it: the balance, PASSING, what follows a death and the systems switched off.
    void journal_changes();
    /// The journal of store() (SMB-M87/Kinetra#426): the seed and balance the world started
    /// with, its lines since, and what they last named, to see what changed.
    std::uint32_t journal_seed_{};
    Balance journal_balance_{};
    std::vector<std::string> journal_;
    DifficultySettings journaled_settings_{journal_balance_.settings};
    EnemyTuning journaled_tuning_{};
    bool journaled_passing_{};
    AfterDeath journaled_after_death_{AfterDeath::restart};
    std::array<bool, GameTick::size> journaled_systems_{};
    /// Marks the cells of the player's normal view in a window of `viewport` pixels as seen,
    /// after forgetting them at a new life (explored()).
    void explore(kinetra::Vec2 viewport);

  public:
    bool debug{}, ghost{};
    /// INVULNERABLE: in Debug Mode, nothing costs the player health or mana.
    bool invulnerable{};
    /// The debug layers and their parts, which the debug menu's LAYERS rows change.
    Layers layers = starting_layers;
    /// STATISTICS and FRAME TIMES, the toggles of the settings panel: the statistics line and
    /// the frame-time graph. They show outside Debug Mode too.
    bool statistics{}, frame_times{};
    /// Whether the large map is open (#489, dotio::map_style): M or a press on the small map
    /// opens it, M or any press closes it, and the world runs on while it shows.
    bool large_map{};
    /// The inspector's check LOCKED, for the session: while it is on, the camera is centered
    /// on the selected enemy, unless the ghost camera is on (camera_target()).
    bool camera_locked{};
    /// How long a trail of the AIDS layer is, in simulated seconds.
    static constexpr double trail_seconds = 3;
    /// Ticks per elapsed second, set by the debug menu's UPS row; real_time_ups is real time.
    /// The base rate that slow motion (time()) is a factor on.
    std::uint64_t ups{real_time_ups};
    /// The most ticks the next advance() may run; a longer backlog is dropped. The session
    /// sets it from its kinetra::TickBudget.
    std::uint64_t tick_limit{default_tick_limit};
    /// A factor on the real time advance() runs the world for, from 1 (all of it) down to 0 (no
    /// tick at all, as if paused): the session's slow-down after a death (#476, D4). It scales
    /// the elapsed time instead of the rate, because a new rate drops the fraction of a tick
    /// already accumulated (kinetra::TickClock::rate), and a rate that changes every frame
    /// would then run no tick at all. Values outside [0, 1] are clamped.
    double run_factor{1};
    /// The debug menu's FPS row; the session applies it to the runtime once per drawn frame.
    kinetra::FrameRateSetting frame_rate_setting;
    /// Which section and which list of the debug menu are open.
    kinetra::DebugFolds folds{"SIMULATION"};
    /// The debug menu's ZOOM row and the steps its buttons asked for.
    kinetra::ZoomControl zoom;
    /// Frames, fixed updates and AI decisions per second, for the statistics line.
    kinetra::RateCounter frame_rate, update_rate, decision_rate;
    /// The rows of the debug menu in display order: the headings SIMULATION, LAYERS, ENEMIES,
    /// SPAWNING and SYSTEMS, each followed by its rows while it is open, then, below a rule,
    /// RESET PARAMETERS; SIMULATION ends with ZOOM and GHOST CAMERA. At most one section is
    /// open; SIMULATION is at the start. PATHS lists its four parts only while it is on.
    /// SYSTEMS has a check per system of game_systems with a row, in tick order, which
    /// switches it off and on. DIFFICULTY is the settings panel's, not a row here.
    ///
    /// The tuning rows change the world's balance (dotio::Simulation::settings) and its enemy
    /// tuning in place, within tuning_step; RESET PARAMETERS restores both and the UPS, and switches every
    /// system of game_tick() on again. The rows follow the contract of kinetra::DebugEntry: they refer to
    /// this application, which must outlive them.
    std::vector<kinetra::DebugEntry> debug_entries();
    /// The systems of a game tick, for the SYSTEMS rows and tests. Switching one off is a
    /// debug function (kinetra::Pipeline): every system is on in a new application, and a
    /// result recorded with one off is not a result of the game.
    GameTick &game_tick() { return tick_; }
    /// The labels of the systems of game_systems that are off, in tick order; empty while every
    /// one runs. The summary (status_text) and the `--inspect` trace name them.
    std::vector<std::string_view> systems_off() const { return kinetra::systems_off(tick_, game_systems); }
    /// Times every decision of the enemies (the DECIDE system) from now on, or stops, for
    /// #248's column `slowest_decision_ms`: a clock read around that system (kinetra::SystemTimes),
    /// which changes nothing in the game. Off in a new application.
    void time_decisions(bool on) { timing_decisions_ = on; }
    /// The wall time of the slowest decision of the enemies while timed, in seconds; zero before
    /// one.
    double slowest_decision() const { return slowest_decision_; }
    /// The run's time: the pause, a queued single tick and the slow-motion speed, which the
    /// time keys, the toolbar's buttons, the debug menu's RUNNING and SINGLE TICK rows, the
    /// and the settings panel's pause all write. The next advance() reads it.
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    /// Whether the world is paused; a paused world still streams and follows the camera.
    bool paused() const { return time_.paused(); }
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
    double interpolation() const { return paused() ? 1.0 : run_.interpolation(); }
    /// A world for `seed` at `difficulty`; the same seed and the same commands give the same run.
    explicit Application(std::uint32_t seed, dotio::Difficulty difficulty = dotio::Difficulty::medium) {
        simulation_->initialize(seed, difficulty);
        start_journal(seed, difficulty);
    }
    /// A world for `seed` that runs with `balance`: its difficulty's world, then its settings and
    /// enemy tuning, unchecked (see dotio::validate). The debug menu's reset restores the preset.
    Application(std::uint32_t seed, const dotio::Balance &balance) : Application(seed, balance.difficulty) {
        simulation_->settings() = balance.settings;
        simulation_->enemy_tuning() = balance.tuning;
        start_journal(seed, balance.difficulty);
    }
    /// Starts over in a fresh world for `seed` with `balance`, as a new Application(seed, balance)
    /// would (#477, same maze again): a new Simulation at the same address, so simulation() stays
    /// valid (reset_count() back to zero), and the tick count, the run clock, the selection, the
    /// trails, the explored map and the decision timings of the old world dropped. The viewer's settings
    /// stay: debug flags, layers, UPS, speed and pause, the systems switched off in the debug menu's SYSTEMS
    /// rows, and the world's after_death(). The same seed and
    /// balance then give the same run for the same commands. References to enemies, the player
    /// and other parts of the old world are invalid afterwards. `balance.difficulty` must be a
    /// difficulty of difficulty_presets: the program ends otherwise.
    void restart(std::uint32_t seed, const dotio::Balance &balance) noexcept;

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
    const kinetra::Trail *trail(std::size_t slot) const { return trails_.find(slot); }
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
    /// The cells the player has seen in this life, for the minimap (#489): every advance() marks
    /// the cells of the player's normal view, the rectangle of the window's size around the
    /// player at the outermost zoom of play (zoom_limits), not the zoomed or Ghost camera. A
    /// death forgets them; a new world starts with a new application.
    const ExploredMap &explored() const { return explored_; }
    /// Half the normal view in a window of `viewport` pixels, in whole cells, rounded up so the
    /// view's edge cells count: what explored() marks on each side of the player's cell.
    static math::GridEntry explored_half(kinetra::Vec2 viewport) {
        const int cell = int(Grid::cell_size);
        return {std::max(0, int(viewport.y * 0.5f)) / cell + 1,
                std::max(0, int(viewport.x * 0.5f)) / cell + 1};
    }
    /// Ticks run since the world started or last restarted.
    std::uint64_t ticks_total() const { return ticks_total_; }
    /// Ticks the last advance() ran, for the session's tick budget; a single tick counts.
    std::uint64_t ticks_run() const { return run_.ticks(); }
    /// Reject destinations overlapping terrain, physical props or active enemies. `point` and
    /// `radius` are in legacy pixels of the resident window, not world units.
    bool teleport_clear(kinetra::Vec2 point, float radius);

    /// Applies one frame of intent, then runs the ticks that `elapsed` seconds are worth at `ups`
    /// times time()'s speed, at most `tick_limit`; none while time() is paused, except one for
    /// its queued step. Each tick applies `commands`, so a held key acts on every tick a frame
    /// runs, a stepped one included, and in slow motion the player slows with everything else.
    /// Throws std::invalid_argument, before anything changes, for a UPS of zero.
    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera);

    // The snapshot (SMB-M87/Kinetra#426, dotio/snapshot.h).

    /// A hash of what decides how the world goes on: the ticks since the start, the deaths, the
    /// survival time, the window's corner, the player's health and mana, and the place and
    /// motion of the player and every enemy, arrow and bolt slot (kinetra::Fingerprint). Equal
    /// for two applications that ran alike, and for one and the application restored() makes of
    /// what it store()d.
    std::uint64_t fingerprint() const;
    /// Writes the world as its recipe and its journal since it started or last restarted: the
    /// seed and balance, then every frame of advance() with its ticks, commands, camera and
    /// debug flags, and each change of the balance, PASSING, what follows a death and the
    /// systems between frames. Text, every number exact; begins with the line `dotio-journal 1`.
    /// The selection, the layers and what only shows are not stored.
    void store(std::ostream &out) const;
    /// The application store() wrote: a new world of its seed and balance given its journal
    /// again, so it stands where the stored one stood. Costs as much as the stored run did.
    /// Behind a pointer, as an application cannot move. Throws std::runtime_error that says what
    /// is wrong for anything that is not such a journal.
    static std::unique_ptr<Application> restored(std::istream &in);
};
} // namespace dotio
