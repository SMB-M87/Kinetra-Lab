#pragma once

#include "dotio/entities/physics_adapter.h"
#include "dotio/world.h"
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

/// The color an enemy and its debug drawings have in each AI state; the PATHS parts of the
/// debug menu show them as swatches.
namespace state_color {
inline constexpr kinetra::Color wander{0, 0.5f, 1}, pursue{1, 0.65f, 0}, attack{1, 0, 0}, recover{0, 1, 0},
    kamikaze{1, 0.3f, 0.3f};
} // namespace state_color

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
    /// World point the player aims at.
    kinetra::Vec2 aim{};
    /// Fire at `aim` this frame; ignored in Ghost.
    bool shoot{};
    /// In Debug Mode with Ghost on: move the player to `teleport_target` if it is clear.
    bool teleport{};
    /// Wheel steps of zoom this frame, positive zooms in; applied in Debug Mode only.
    float zoom_steps{};
    /// World point a teleport goes to.
    kinetra::Vec2 teleport_target{};
};

/// Own the ported world at a stable address: enemies and state objects reference it.
/// Legacy movement uses 60-Hz frame units; AI decisions run at the original 20 Hz,
/// now sequentially on the main thread rather than racing the update/render loop.
class Application {
    std::unique_ptr<dotio::World> world_ = std::make_unique<dotio::World>();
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
    void mark_aided() {
        const auto *selected = selected_enemy();
        const bool shown = debug && aids;
        for (auto &enemy : world_->get_enemies())
            enemy.aided = shown && (aid_parts.all_bodies || &enemy == selected);
    }
    /// Adds the drawn position of every aided enemy to its trail and forgets the others.
    void update_trails() {
        std::vector<KeptTrail> kept;
        if (debug && aids && aid_parts.trail) {
            // Drawn between the last two ticks: one tick back and the share of the next, or the
            // last tick itself while paused (interpolation() is one then).
            const double time = (double(ticks_total_) - 1 + interpolation()) * tick_seconds;
            const auto offset = world_->world_offset();
            auto &enemies = world_->get_enemies();
            for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
                const auto &enemy = enemies[slot];
                if (!enemy.is_active || !enemy.aided)
                    continue;
                KeptTrail trail{{slot, enemy.generation()}};
                for (auto &old : trails_)
                    if (old.enemy.slot == slot && old.enemy.generation == enemy.generation())
                        trail.trail = std::move(old.trail);
                // The enemy's object follows the player in moving_objects().
                const std::size_t object = slot + 1;
                auto drawn = enemy.position + offset;
                if (object < before_tick_.size() && object < after_tick_.size() && before_tick_[object] &&
                    after_tick_[object] && *after_tick_[object] == drawn)
                    drawn = *before_tick_[object] +
                            (*after_tick_[object] - *before_tick_[object]) * float(interpolation());
                const auto times = trail.trail.times();
                trail.trail.add(times.empty() ? time : std::max(time, times.back()), drawn);
                kept.push_back(std::move(trail));
            }
        }
        trails_ = std::move(kept);
    }

    void add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
        kinetra_lab::add_run_rows(entries, {.running = [this] { return !paused; },
                                            .toggle = [this] { paused = !paused; },
                                            .single_tick =
                                                [this] {
                                                    // A tick is only single in a world that stands still.
                                                    paused = true;
                                                    step_requested_ = true;
                                                }});
        entries.push_back(kinetra_lab::ups_entry(ups));
        entries.push_back(frame_rate_setting.entry());
        entries.push_back(kinetra::debug_check("INVULNERABLE", invulnerable));
    }

    void add_layer_entries(std::vector<kinetra::DebugEntry> &entries) {
        entries.push_back(kinetra::debug_layer("VELOCITY", vectors, layer_color::vectors));
        // As in i4sim and Demo, a layer lists its parts only while it is on; FORCES is drawn
        // in the colors of its parts, so it shows no swatch of its own.
        entries.push_back(kinetra::debug_check("FORCES", forces));
        if (forces) {
            using kinetra::debug_layer;
            entries.push_back(debug_layer("STATE", force_parts.state, layer_color::state_force, 2));
            entries.push_back(debug_layer("PASSING", force_parts.passing, layer_color::passing_force, 2));
            entries.push_back(
                debug_layer("SEPARATION", force_parts.separation, layer_color::separation_force, 2));
            entries.push_back(debug_layer("RESULT", force_parts.result, layer_color::result_force, 2));
        }
        // The aids explain one enemy's motion; ALL BODIES is a part like the others.
        entries.push_back(kinetra::debug_check("AIDS", aids));
        if (aids) {
            using kinetra::debug_layer;
            entries.push_back(debug_layer("ENCOUNTER", aid_parts.encounter, layer_color::encounter, 2));
            entries.push_back(debug_layer("WANTED", aid_parts.wanted, layer_color::wanted, 2));
            entries.push_back(debug_layer("TRAIL", aid_parts.trail, layer_color::trail, 2));
            entries.push_back(debug_layer("SENSING", aid_parts.sensing, layer_color::sensing, 2));
            entries.push_back(kinetra::debug_check("ALL BODIES", aid_parts.all_bodies, 2));
        }
        entries.push_back(kinetra::debug_check("PATHS", paths[0]));
        // Each part of PATHS is drawn in the color of its AI state.
        if (paths[0]) {
            entries.push_back(kinetra::debug_layer("WANDER", paths[1], state_color::wander, 2));
            entries.push_back(kinetra::debug_layer("PURSUE", paths[2], state_color::pursue, 2));
            entries.push_back(kinetra::debug_layer("KAMIKAZE", paths[3], state_color::kamikaze, 2));
            entries.push_back(kinetra::debug_layer("RECOVERY", paths[4], state_color::recover, 2));
        }
        entries.push_back(kinetra::debug_layer("COLLISION SHAPES", collisions, layer_color::collisions));
        entries.push_back(kinetra::debug_layer("ACTIVE AGENTS", active_agents, layer_color::active_agents));
        entries.push_back(kinetra::debug_check("AI STATES", ai));
        entries.push_back(kinetra::debug_layer("HIDING HITS", paths[5], layer_color::hiding_hits));
    }

    void add_enemy_entries(std::vector<kinetra::DebugEntry> &entries) {
        using kinetra::debug_number;
        auto &settings = world_->settings();
        auto &tuning = world_->enemy_tuning();
        const auto wander_name = [](dotio::WanderMode mode) {
            return mode == dotio::WanderMode::path ? "PATH" : "STEERING";
        };
        folds.choices<dotio::WanderMode>(
            entries, {.label = "WANDER",
                      .values = {dotio::WanderMode::steering, dotio::WanderMode::path},
                      .name = wander_name,
                      .current = [&tuning] { return tuning.wander; },
                      .choose = [&tuning](dotio::WanderMode mode) { tuning.wander = mode; }});
        entries.push_back(debug_number("MOVE SPEED", settings.movement_multiplier, tuning_step::movement));
        entries.push_back(
            debug_number("FIRE INTERVAL", settings.fire_interval_multiplier, tuning_step::fire_interval));
        entries.push_back(
            debug_number("ARROW SPEED", settings.projectile_speed, tuning_step::projectile_speed));
        entries.push_back(debug_number("PREDICTION", settings.prediction, tuning_step::prediction));
        entries.push_back(kinetra::debug_count("PURSUIT CYCLES", settings.pursuit_cycles,
                                               tuning_step::fewest_pursuit_cycles,
                                               tuning_step::most_pursuit_cycles));
        entries.push_back(kinetra::debug_count("HITS", settings.enemy_hits, tuning_step::fewest_hits,
                                               tuning_step::most_hits));
        entries.push_back(debug_number("WANDER FORCE", tuning.wander_force, tuning_step::state_force));
        entries.push_back(debug_number("ATTACK FORCE", tuning.attack_force, tuning_step::state_force));
        entries.push_back(debug_number("PURSUE FORCE", tuning.pursue_force, tuning_step::state_force));
        entries.push_back(debug_number("RECOVER FORCE", tuning.recover_force, tuning_step::state_force));
        entries.push_back(debug_number("KAMIKAZE FORCE", tuning.kamikaze_force, tuning_step::state_force));
        entries.push_back({.label = "PASSING",
                           .action = [this] { world_->set_passing(!world_->passing()); },
                           .kind = kinetra::DebugEntryKind::check,
                           .active = [this] { return world_->passing(); },
                           .depth = 1});
    }

    void add_spawning_entries(std::vector<kinetra::DebugEntry> &entries) {
        auto &settings = world_->settings();
        entries.push_back(kinetra::debug_count("ACTIVE LIMIT", settings.active_spawn_limit,
                                               tuning_step::smallest_spawn_limit,
                                               tuning_step::largest_spawn_limit));
        entries.push_back(
            kinetra::debug_number("SPAWN RATE", settings.spawn_rate_multiplier, tuning_step::spawn_rate));
        entries.push_back(
            kinetra::debug_number("CROWD LOAD", settings.crowd_load_multiplier, tuning_step::crowd_load));
        entries.push_back(
            kinetra::debug_number("SPACING", settings.spawn_spacing, tuning_step::spawn_spacing));
    }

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
    /// reach, its trail and the partition cells it searched for neighbors to push out of.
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
    /// The tuning rows change the world's balance (dotio::World::settings) and its enemy
    /// tuning in place, within tuning_step; RESET PARAMETERS restores both and the UPS. The rows follow the
    /// contract of kinetra::DebugEntry: they refer to this application, which must outlive them.
    std::vector<kinetra::DebugEntry> debug_entries() {
        std::vector<kinetra::DebugEntry> entries;
        folds.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                                 {"LAYERS", [this](auto &rows) { add_layer_entries(rows); }},
                                 {"ENEMIES", [this](auto &rows) { add_enemy_entries(rows); }},
                                 {"SPAWNING", [this](auto &rows) { add_spawning_entries(rows); }}});
        entries.push_back(kinetra_lab::zoom_entry(zoom));
        entries.push_back(kinetra::debug_check("GHOST CAMERA", ghost, 0));
        entries.push_back({.label = "RESET PARAMETERS", .action = [this] {
                               world_->reset_tuning();
                               world_->set_passing(false);
                               ups = real_time_ups;
                           }});
        return entries;
    }
    /// The PATHS layer and its parts: [0] the layer, [1] WANDER, [2] PURSUE, [3] KAMIKAZE,
    /// [4] RECOVERY, and [5] the separate HIDING HITS layer.
    std::array<bool, 6> paths{};
    /// The player and every enemy, arrow and bolt slot, in a fixed order: the objects that
    /// move each tick and that drawing interpolates. Pointers stay valid as long as the world.
    std::vector<dotio::StaticObject *> moving_objects() {
        std::vector<dotio::StaticObject *> result{&world_->get_player()};
        for (auto &enemy : world_->get_enemies())
            result.push_back(&enemy);
        for (auto &arrow : world_->get_arrows())
            result.push_back(&arrow);
        for (auto &bolt : world_->get_bolts())
            result.push_back(&bolt);
        return result;
    }
    /// Positions of moving_objects() including the world offset, so a streaming shift between
    /// two snapshots cancels out; empty for an inactive slot.
    std::vector<std::optional<kinetra::Vec2>> moving_positions() {
        const auto offset = world_->world_offset();
        std::vector<std::optional<kinetra::Vec2>> result;
        for (const auto *object : moving_objects())
            result.push_back(object->is_active ? std::optional{object->position + offset} : std::nullopt);
        return result;
    }
    /// moving_positions() before and after the last tick, for drawing between them.
    const std::vector<std::optional<kinetra::Vec2>> &before_tick() const { return before_tick_; }
    const std::vector<std::optional<kinetra::Vec2>> &after_tick() const { return after_tick_; }
    /// Fraction of the next tick already accumulated, in [0, 1); one while paused, so a
    /// paused frame shows the exact state.
    double interpolation() const { return paused ? 1.0 : run_.interpolation(); }
    /// A world for `seed` at `difficulty`; the same seed and the same commands give the same run.
    explicit Application(std::uint32_t seed, dotio::Difficulty difficulty = dotio::Difficulty::medium) {
        world_->initialize(seed, difficulty);
    }

    struct AgentCounts {
        int loaded{}, active{};
    };
    /// Count resident live enemies, including frozen residents; unused pool slots are excluded.
    AgentCounts agent_counts() const {
        AgentCounts counts;
        for (const auto &enemy : world_->get_enemies())
            if (enemy.is_active) {
                ++counts.loaded;
                counts.active += !enemy.frozen;
            }
        return counts;
    }
    dotio::World &world() { return *world_; }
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
    bool teleport_clear(kinetra::Vec2 point, float radius) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 10000000 ||
            std::abs(point.y) > 10000000)
            return false;
        auto candidate = physics_body(world_->get_player());
        candidate.position = point;
        candidate.radius = radius;
        const auto area = kinetra::bounds(candidate);
        const float cell = dotio::Grid::cell_size;
        const int first_row = int(std::floor(area.min.y / cell));
        const int last_row = int(std::floor(area.max.y / cell));
        const int first_col = int(std::floor(area.min.x / cell));
        const int last_col = int(std::floor(area.max.x / cell));
        for (int row = first_row; row <= last_row; ++row)
            for (int col = first_col; col <= last_col; ++col) {
                if (!world_->teleport_cell(row, col))
                    continue;
                kinetra::Body wall;
                wall.shape = kinetra::Shape::box;
                wall.position = {(float(col) + 0.5f) * cell, (float(row) + 0.5f) * cell};
                wall.half_extents = {cell / 2, cell / 2};
                if (kinetra::collide(candidate, wall))
                    return false;
            }
        for (const auto &enemy : world_->get_enemies())
            if (enemy.is_active && kinetra::collide(candidate, physics_body(enemy)))
                return false;
        for (const auto &object : world_->get_objects())
            if (kinetra::collide(candidate, object.body))
                return false;
        return true;
    }

    /// Throws std::invalid_argument, before anything changes, for a UPS of zero.
    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera) {
        if (ups == 0)
            throw std::invalid_argument("UPS must be at least one");
        if (debug && ghost && commands.teleport) {
            auto &player = world_->get_player();
            const auto candidate = from_world(commands.teleport_target);
            if (teleport_clear(candidate, player.radius)) {
                player.position = candidate;
                player.velocity = {};
            }
        }
        if (!debug)
            ghost = false;
        // The ZOOM row's steps are taken even outside debug mode, so none is left over for
        // the frame that switches it on.
        kinetra::zoom(camera, commands.zoom_steps + zoom.take_steps(),
                      debug ? debug_zoom_limits : zoom_limits);
        zoom.observe(camera);
        if (ghost) {
            const auto pan = kinetra::normalized(commands.camera_pan + commands.direction);
            world_->get_ghost().position +=
                from_world(pan * kinetra::pan_step(camera, elapsed, ghost_pan_pixels_per_second));
        }
        const auto initial_shift = world_->stream_around_player();
        const auto center = world_->get_player().position;
        // A single tick runs in a paused world: exactly one, whatever time has passed.
        const bool single_tick = paused && std::exchange(step_requested_, false);
        const auto mode = !paused       ? kinetra::RunMode::running
                          : single_tick ? kinetra::RunMode::single_tick
                                        : kinetra::RunMode::paused;
        // A new rate starts from the last tick, and no time passes while paused.
        run_.follow_rate(double(ups));
        const int steps = static_cast<int>(run_.advance(elapsed, tick_limit, mode));
        // Lifecycle bounds do not shrink when the player zooms in, avoiding spawn churn.
        // Legacy coordinates use 25 pixels per world unit: 0.9 * 25 / (2 * 2.5) = 4.5.
        world_->stream_enemies(center, {camera.viewport.x * 0.5f, camera.viewport.y * 0.5f},
                               {camera.viewport.x * 4.5f, camera.viewport.y * 4.5f},
                               {camera.viewport.x * 6.25f, camera.viewport.y * 6.25f},
                               float(steps * tick_seconds));
        auto aim = from_world(commands.aim) - initial_shift;
        frame_rate.count();
        // Snapshots from before a pause would draw the first running frames behind the state
        // shown while paused; start from the current state instead.
        if (run_.resumed())
            before_tick_ = after_tick_ = moving_positions();
        std::uint64_t resets_before_tick = 0;
        mark_aided();
        for (int step = 0; step < steps; ++step) {
            ++ticks_total_;
            auto &player = world_->get_player();
            player.heading =
                ghost ? kinetra::Vec2{} : kinetra::Vec2{commands.direction.x, -commands.direction.y};
            if (step == steps - 1) {
                before_tick_ = moving_positions();
                resets_before_tick = world_->reset_count();
            }
            player.speed = 1;
            player.update(1);
            update_rate.count();
            aim -= world_->stream_around_player();
            world_->grid().handle_grid_collision(player);
            if (commands.shoot && !ghost)
                player.shoot(aim, debug && invulnerable);
            if (++tick_ == 3) {
                tick_ = 0;
                decision_rate.count();
                for (auto &enemy : world_->get_enemies())
                    if (enemy.is_active && !enemy.frozen) {
                        enemy.debug = debug && invulnerable;
                        enemy.tick();
                    }
            }
            world_->update_enemies(1, debug && invulnerable);
            world_->update_objects(1);
            world_->update_bolts(1);
            world_->update_arrows(1, debug && invulnerable);
            // Clamp rewards from contact kills as well as projectile kills.
            player.health = std::clamp(player.health, 0.f, player.max_health);
            player.mana = std::clamp(player.mana, 0.f, player.max_mana);
            if (step == steps - 1) {
                after_tick_ = moving_positions();
                // A death respawned the player and cleared the projectiles: nothing to blend.
                if (world_->reset_count() != resets_before_tick)
                    before_tick_ = after_tick_;
            }
        }
        frame_rate.advance(elapsed);
        update_rate.advance(elapsed);
        decision_rate.advance(elapsed);
        const auto *followed = camera_target();
        camera.position = to_world(ghost      ? world_->get_ghost().position
                                   : followed ? followed->position
                                              : world_->get_player().position);
        update_trails();
    }
};
} // namespace dotio
