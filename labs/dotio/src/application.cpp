#include "dotio/application.h"
#include "dotio/debug/menu.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace dotio {
void Application::mark_aided() {
    const auto *selected = selected_enemy();
    const bool shown = debug && layers.selected(Layer::aids);
    for (auto &enemy : simulation_->get_enemies())
        enemy.aided = shown && (layers.selected(Layer::all_bodies) || &enemy == selected);
}

std::vector<kinetra::DebugEntry> Application::debug_entries() {
    return debug_menu(*this);
}

std::vector<dotio::StaticObject *> Application::moving_objects() {
    return dotio::moving_objects(*simulation_);
}

std::vector<std::optional<kinetra::Vec2>> Application::moving_positions() {
    return dotio::moving_positions(*simulation_);
}

void Application::restart(std::uint32_t seed, const dotio::Balance &balance) noexcept {
    // A new world at the old one's address: the enemies and the state objects point at their
    // world, and callers keep a reference to it across frames. noexcept: a throw between the two
    // calls would leave no world there.
    const AfterDeath after_death = simulation_->after_death();
    dotio::Simulation *world = simulation_.get();
    std::destroy_at(world);
    std::construct_at(world);
    world->initialize(seed, balance.difficulty);
    world->settings() = balance.settings;
    world->enemy_tuning() = balance.tuning;
    world->set_after_death(after_death);
    start_journal(seed, balance.difficulty);
    run_ = kinetra::RunClock{double(real_time_ups)};
    // A fresh count to the enemies' next decision; the systems the viewer switched off stay off.
    const GameTick before = tick_;
    tick_ = {};
    for (std::size_t system = 0; system < GameTick::size; ++system)
        if (!before.enabled(system))
            tick_.disable(system);
    before_tick_.clear();
    after_tick_.clear();
    selected_enemy_.reset();
    ticks_total_ = 0;
    system_times_ = {};
    slowest_decision_ = 0;
    trails_ = AidTrails{trail_seconds};
    explored_.clear();
    explored_life_ = 0;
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
    auto candidate = simulation_->get_player().body;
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
        if (enemy.is_active && kinetra::collide(candidate, enemy.body))
            return false;
    for (const auto &object : simulation_->get_objects())
        if (kinetra::collide(candidate, object.body))
            return false;
    return true;
}

void Application::advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera) {
    if (ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    // Ghost needs Debug Mode; a teleport needs both, so the check comes first in play() alike.
    if (!debug)
        ghost = false;
    // The ZOOM row's steps are taken even outside debug mode, so none is left over for
    // the frame that switches it on.
    kinetra::zoom(camera, commands.zoom_steps + zoom.take_steps(), debug ? debug_zoom_limits : zoom_limits);
    zoom.observe(camera);
    // Only the world runs at the UPS, slowed by the speed; the camera keeps real time. A new
    // rate starts from the last tick, and no time passes while paused. A single tick runs in a
    // paused world: exactly one, whatever time has passed. The tick's length stays, so slow
    // motion shows the same ticks in more frames.
    const double rate = time_.rate(double(ups));
    const bool rate_changed = run_.rate() != rate;
    run_.follow_rate(rate);
    // The slow-down after a death scales the run's time; at zero the world stands still and a
    // queued single step waits for the next round.
    const double factor = std::clamp(std::isfinite(run_factor) ? run_factor : 1.0, 0.0, 1.0);
    const auto mode = factor > 0 ? time_.mode() : kinetra::RunMode::paused;
    const int steps = static_cast<int>(run_.advance(elapsed * factor, tick_limit, mode));
    journal_changes();
    journal_frame(elapsed, steps, commands, camera);
    play(elapsed, steps, commands, camera, run_.resumed() || rate_changed);
}

void Application::play(double elapsed, int steps, const Commands &commands, kinetra::Camera2D &camera,
                       bool fresh) {
    if (debug && ghost && commands.teleport) {
        auto &player = simulation_->get_player();
        const auto candidate = from_world(commands.teleport_target);
        if (teleport_clear(candidate, player.body.radius)) {
            player.body.position = candidate;
            player.body.velocity = {};
        }
    }
    if (ghost) {
        const auto pan = kinetra::normalized(commands.camera_pan + commands.direction);
        simulation_->get_ghost().body.position +=
            from_world(pan * kinetra::pan_step(camera, elapsed, ghost_pan_pixels_per_second));
    }
    const auto initial_shift = simulation_->stream_around_player();
    const auto center = simulation_->get_player().body.position;
    // Lifecycle bounds do not shrink when the player zooms in, avoiding spawn churn.
    // Legacy coordinates use 25 pixels per world unit: 0.9 * 25 / (2 * 2.5) = 4.5.
    simulation_->stream_enemies(center, {camera.viewport.x * 0.5f, camera.viewport.y * 0.5f},
                                {camera.viewport.x * 4.5f, camera.viewport.y * 4.5f},
                                {camera.viewport.x * 6.25f, camera.viewport.y * 6.25f},
                                float(steps * tick_seconds));
    auto aim = from_world(commands.aim) - initial_shift;
    frame_rate.count();
    // Snapshots from before a pause would draw the first running frames behind the state
    // shown while paused, and those from before a change of rate, which starts the blend from
    // zero, a tick behind; start from the current state instead.
    if (fresh)
        before_tick_ = after_tick_ = moving_positions();
    std::uint64_t resets_before_tick = 0;
    mark_aided();
    const TickInput input{.heading = ghost ? kinetra::Vec2{} : kinetra::flip_y(commands.direction),
                          .shoot = commands.shoot && !ghost,
                          .invulnerable = debug && invulnerable};
    for (int step = 0; step < steps; ++step) {
        ++ticks_total_;
        if (step == steps - 1) {
            before_tick_ = moving_positions();
            resets_before_tick = simulation_->reset_count();
        }
        update_rate.count();
        TickContext tick{*simulation_, input, aim};
        if (timing_decisions_) {
            system_times_.clear();
            tick_.run(tick, system_times_);
            if (tick.decided)
                slowest_decision_ = std::max(slowest_decision_, system_times_.seconds(decide_system));
        } else {
            tick_.run(tick);
        }
        if (tick.decided)
            decision_rate.count();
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
    camera.position = to_world(ghost      ? simulation_->get_ghost().body.position
                               : followed ? followed->body.position
                                          : simulation_->get_player().body.position);
    // Drawn between the last two ticks: one tick back and the share of the next, or the last
    // tick itself while paused (interpolation() is one then).
    trails_.update(debug && layers.shows(Layer::trail), *simulation_,
                   (double(ticks_total_) - 1 + interpolation()) * tick_seconds, before_tick_, after_tick_,
                   interpolation());
    explore(camera.viewport);
}

void Application::explore(kinetra::Vec2 viewport) {
    if (simulation_->reset_count() != explored_life_) {
        explored_.clear();
        explored_life_ = simulation_->reset_count();
    }
    math::GridEntry cell;
    math::GridEntry::from_world(simulation_->get_player().body.position, {}, Grid::cell_size, Grid::grid_size,
                                cell);
    const auto corner = simulation_->window_corner();
    const auto half = explored_half(viewport);
    const int row = corner.row + cell.row, column = corner.column + cell.column;
    explored_.mark({row - half.row, column - half.column, row + half.row, column + half.column},
                   [this, corner](int absolute_row, int absolute_column) {
                       return simulation_->terrain_cell(absolute_row - corner.row,
                                                        absolute_column - corner.column) != 0;
                   });
}
} // namespace dotio
