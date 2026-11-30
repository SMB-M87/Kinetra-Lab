#include "dotio/application.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace dotio {
void Application::mark_aided() {
    const auto *selected = selected_enemy();
    const bool shown = debug && layers.aids;
    for (auto &enemy : simulation_->get_enemies())
        enemy.aided = shown && (layers.aid_parts.all_bodies || &enemy == selected);
}

void Application::update_trails() {
    std::vector<KeptTrail> kept;
    if (debug && layers.aids && layers.aid_parts.trail) {
        // Drawn between the last two ticks: one tick back and the share of the next, or the
        // last tick itself while paused (interpolation() is one then).
        const double time = (double(ticks_total_) - 1 + interpolation()) * tick_seconds;
        const auto offset = simulation_->world_offset();
        auto &enemies = simulation_->get_enemies();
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

void Application::add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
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

void Application::add_layer_entries(std::vector<kinetra::DebugEntry> &entries) {
    entries.push_back(kinetra::debug_layer("VELOCITY", layers.vectors, layer_color::vectors));
    // As in i4sim and Demo, a layer lists its parts only while it is on; FORCES is drawn
    // in the colors of its parts, so it shows no swatch of its own.
    entries.push_back(kinetra::debug_check("FORCES", layers.forces));
    if (layers.forces) {
        using kinetra::debug_layer;
        entries.push_back(debug_layer("STATE", layers.force_parts.state, layer_color::state_force, 2));
        entries.push_back(debug_layer("PASSING", layers.force_parts.passing, layer_color::passing_force, 2));
        entries.push_back(
            debug_layer("SEPARATION", layers.force_parts.separation, layer_color::separation_force, 2));
        entries.push_back(debug_layer("RESULT", layers.force_parts.result, layer_color::result_force, 2));
    }
    // The aids explain one enemy's motion; ALL BODIES is a part like the others.
    entries.push_back(kinetra::debug_check("AIDS", layers.aids));
    if (layers.aids) {
        using kinetra::debug_layer;
        entries.push_back(debug_layer("ENCOUNTER", layers.aid_parts.encounter, layer_color::encounter, 2));
        entries.push_back(debug_layer("WANTED", layers.aid_parts.wanted, layer_color::wanted, 2));
        entries.push_back(debug_layer("TRAIL", layers.aid_parts.trail, layer_color::trail, 2));
        entries.push_back(debug_layer("SENSING", layers.aid_parts.sensing, layer_color::sensing, 2));
        entries.push_back(kinetra::debug_check("ALL BODIES", layers.aid_parts.all_bodies, 2));
    }
    entries.push_back(kinetra::debug_check("PATHS", layers.paths[0]));
    // Each part of PATHS is drawn in the color of its AI state.
    if (layers.paths[0]) {
        entries.push_back(kinetra::debug_layer("WANDER", layers.paths[1], state_color::wander, 2));
        entries.push_back(kinetra::debug_layer("PURSUE", layers.paths[2], state_color::pursue, 2));
        entries.push_back(kinetra::debug_layer("KAMIKAZE", layers.paths[3], state_color::kamikaze, 2));
        entries.push_back(kinetra::debug_layer("RECOVERY", layers.paths[4], state_color::recover, 2));
    }
    entries.push_back(kinetra::debug_layer("COLLISION SHAPES", layers.collisions, layer_color::collisions));
    entries.push_back(
        kinetra::debug_layer("ACTIVE AGENTS", layers.active_agents, layer_color::active_agents));
    entries.push_back(kinetra::debug_check("AI STATES", layers.ai));
    entries.push_back(kinetra::debug_layer("HIDING HITS", layers.paths[5], layer_color::hiding_hits));
}

void Application::add_enemy_entries(std::vector<kinetra::DebugEntry> &entries) {
    using kinetra::debug_number;
    auto &settings = simulation_->settings();
    auto &tuning = simulation_->enemy_tuning();
    const auto wander_name = [](dotio::WanderMode mode) {
        return mode == dotio::WanderMode::path ? "PATH" : "STEERING";
    };
    folds.choices<dotio::WanderMode>(entries,
                                     {.label = "WANDER",
                                      .values = {dotio::WanderMode::steering, dotio::WanderMode::path},
                                      .name = wander_name,
                                      .current = [&tuning] { return tuning.wander; },
                                      .choose = [&tuning](dotio::WanderMode mode) { tuning.wander = mode; }});
    entries.push_back(debug_number("MOVE SPEED", settings.movement_multiplier, tuning_step::movement));
    entries.push_back(
        debug_number("FIRE INTERVAL", settings.fire_interval_multiplier, tuning_step::fire_interval));
    entries.push_back(debug_number("ARROW SPEED", settings.projectile_speed, tuning_step::projectile_speed));
    entries.push_back(debug_number("PREDICTION", settings.prediction, tuning_step::prediction));
    entries.push_back(kinetra::debug_count("PURSUIT CYCLES", settings.pursuit_cycles,
                                           tuning_step::fewest_pursuit_cycles,
                                           tuning_step::most_pursuit_cycles));
    entries.push_back(
        kinetra::debug_count("HITS", settings.enemy_hits, tuning_step::fewest_hits, tuning_step::most_hits));
    entries.push_back(debug_number("WANDER FORCE", tuning.wander_force, tuning_step::state_force));
    entries.push_back(debug_number("ATTACK FORCE", tuning.attack_force, tuning_step::state_force));
    entries.push_back(debug_number("PURSUE FORCE", tuning.pursue_force, tuning_step::state_force));
    entries.push_back(debug_number("RECOVER FORCE", tuning.recover_force, tuning_step::state_force));
    entries.push_back(debug_number("KAMIKAZE FORCE", tuning.kamikaze_force, tuning_step::state_force));
    entries.push_back({.label = "PASSING",
                       .action = [this] { simulation_->set_passing(!simulation_->passing()); },
                       .kind = kinetra::DebugEntryKind::check,
                       .active = [this] { return simulation_->passing(); },
                       .depth = 1});
}

void Application::add_spawning_entries(std::vector<kinetra::DebugEntry> &entries) {
    auto &settings = simulation_->settings();
    entries.push_back(kinetra::debug_count("ACTIVE LIMIT", settings.active_spawn_limit,
                                           tuning_step::smallest_spawn_limit,
                                           tuning_step::largest_spawn_limit));
    entries.push_back(
        kinetra::debug_number("SPAWN RATE", settings.spawn_rate_multiplier, tuning_step::spawn_rate));
    entries.push_back(
        kinetra::debug_number("CROWD LOAD", settings.crowd_load_multiplier, tuning_step::crowd_load));
    entries.push_back(kinetra::debug_number("SPACING", settings.spawn_spacing, tuning_step::spawn_spacing));
}

std::vector<kinetra::DebugEntry> Application::debug_entries() {
    std::vector<kinetra::DebugEntry> entries;
    folds.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                             {"LAYERS", [this](auto &rows) { add_layer_entries(rows); }},
                             {"ENEMIES", [this](auto &rows) { add_enemy_entries(rows); }},
                             {"SPAWNING", [this](auto &rows) { add_spawning_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(zoom));
    entries.push_back(kinetra::debug_check("GHOST CAMERA", ghost, 0));
    entries.push_back({.label = "RESET PARAMETERS", .action = [this] {
                           simulation_->reset_tuning();
                           simulation_->set_passing(false);
                           ups = real_time_ups;
                       }});
    return entries;
}

std::vector<dotio::StaticObject *> Application::moving_objects() {
    std::vector<dotio::StaticObject *> result{&simulation_->get_player()};
    for (auto &enemy : simulation_->get_enemies())
        result.push_back(&enemy);
    for (auto &arrow : simulation_->get_arrows())
        result.push_back(&arrow);
    for (auto &bolt : simulation_->get_bolts())
        result.push_back(&bolt);
    return result;
}

std::vector<std::optional<kinetra::Vec2>> Application::moving_positions() {
    const auto offset = simulation_->world_offset();
    std::vector<std::optional<kinetra::Vec2>> result;
    for (const auto *object : moving_objects())
        result.push_back(object->is_active ? std::optional{object->position + offset} : std::nullopt);
    return result;
}

Application::AgentCounts Application::agent_counts() const {
    AgentCounts counts;
    for (const auto &enemy : simulation_->get_enemies())
        if (enemy.is_active) {
            ++counts.loaded;
            counts.active += !enemy.frozen;
        }
    return counts;
}

bool Application::teleport_clear(kinetra::Vec2 point, float radius) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || std::abs(point.x) > 10000000 ||
        std::abs(point.y) > 10000000)
        return false;
    auto candidate = physics_body(simulation_->get_player());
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
            if (!simulation_->teleport_cell(row, col))
                continue;
            kinetra::Body wall;
            wall.shape = kinetra::Shape::box;
            wall.position = {(float(col) + 0.5f) * cell, (float(row) + 0.5f) * cell};
            wall.half_extents = {cell / 2, cell / 2};
            if (kinetra::collide(candidate, wall))
                return false;
        }
    for (const auto &enemy : simulation_->get_enemies())
        if (enemy.is_active && kinetra::collide(candidate, physics_body(enemy)))
            return false;
    for (const auto &object : simulation_->get_objects())
        if (kinetra::collide(candidate, object.body))
            return false;
    return true;
}

void Application::advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera) {
    if (ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    if (debug && ghost && commands.teleport) {
        auto &player = simulation_->get_player();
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
    kinetra::zoom(camera, commands.zoom_steps + zoom.take_steps(), debug ? debug_zoom_limits : zoom_limits);
    zoom.observe(camera);
    if (ghost) {
        const auto pan = kinetra::normalized(commands.camera_pan + commands.direction);
        simulation_->get_ghost().position +=
            from_world(pan * kinetra::pan_step(camera, elapsed, ghost_pan_pixels_per_second));
    }
    const auto initial_shift = simulation_->stream_around_player();
    const auto center = simulation_->get_player().position;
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
    simulation_->stream_enemies(center, {camera.viewport.x * 0.5f, camera.viewport.y * 0.5f},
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
        auto &player = simulation_->get_player();
        player.heading = ghost ? kinetra::Vec2{} : kinetra::Vec2{commands.direction.x, -commands.direction.y};
        if (step == steps - 1) {
            before_tick_ = moving_positions();
            resets_before_tick = simulation_->reset_count();
        }
        player.speed = 1;
        player.update(1);
        update_rate.count();
        aim -= simulation_->stream_around_player();
        simulation_->grid().handle_grid_collision(player);
        if (commands.shoot && !ghost)
            player.shoot(aim, debug && invulnerable);
        if (++tick_ == 3) {
            tick_ = 0;
            decision_rate.count();
            for (auto &enemy : simulation_->get_enemies())
                if (enemy.is_active && !enemy.frozen) {
                    enemy.invulnerable = debug && invulnerable;
                    enemy.tick();
                }
        }
        simulation_->update_enemies(1, debug && invulnerable);
        simulation_->update_objects(1);
        simulation_->update_bolts(1);
        simulation_->update_arrows(1, debug && invulnerable);
        // Clamp rewards from contact kills as well as projectile kills.
        player.health = std::clamp(player.health, 0.f, player.max_health);
        player.mana = std::clamp(player.mana, 0.f, player.max_mana);
        if (step == steps - 1) {
            after_tick_ = moving_positions();
            // A death respawned the player and cleared the projectiles: nothing to blend.
            if (simulation_->reset_count() != resets_before_tick)
                before_tick_ = after_tick_;
        }
    }
    frame_rate.advance(elapsed);
    update_rate.advance(elapsed);
    decision_rate.advance(elapsed);
    const auto *followed = camera_target();
    camera.position = to_world(ghost      ? simulation_->get_ghost().position
                               : followed ? followed->position
                                          : simulation_->get_player().position);
    update_trails();
}
} // namespace dotio
