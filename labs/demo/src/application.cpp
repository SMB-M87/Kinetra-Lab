#include "demo/application.h"
#include "journal_text.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace demo {
namespace {
constexpr kinetra::Vec2 falling_gravity{0, -9.81f};

/// The frame's click as the world gets it. A teleport needs the ghost camera, which turns
/// every other click but clear_selection into a teleport; none without a click.
std::optional<PointerCommand> world_pointer(const FrameCommands &commands) {
    const bool ghost = commands.debug && commands.ghost;
    if (!commands.pointer || (commands.pointer->action == PointerAction::teleport && !ghost))
        return std::nullopt;
    auto pointer = *commands.pointer;
    if (ghost && pointer.action != PointerAction::clear_selection)
        pointer.action = PointerAction::teleport;
    return pointer;
}
} // namespace

Application::Application(int agent_count, std::uint32_t seed, Scenario scenario)
    : simulation_(agent_count, seed, scenario), gravity_(scenario == Scenario::gravity),
      falls_alone_(gravity_) {
    apply_gravity(false);
    start_journal("scenario " + std::to_string(agent_count) + ' ' + std::to_string(seed) + ' ' +
                  std::to_string(int(scenario)));
}

Application::Application(std::uint32_t seed, const SceneLayout &layout, std::string name)
    : simulation_(layout, seed, std::move(name)), gravity_(layout.props), falls_alone_(layout.props) {
    apply_gravity(false);
    start_journal(layout_recipe(seed, simulation_.name(), layout));
}

void Application::apply_gravity(bool debug_mode) {
    // Debug Mode gates gravity in every scene but Gravity and a file with its props, whose
    // shapes fall without it.
    const bool falls = gravity_ && (debug_mode || falls_alone_);
    simulation_.set_gravity(falls ? falling_gravity : kinetra::Vec2{});
}

void Application::apply_actions(const FrameCommands &commands) {
    simulation_.record_forces(commands.forces);
    simulation_.record_aids(commands.aids);
    if (commands.toggle_lock)
        camera_locked_ = !camera_locked_;
    apply_gravity(commands.debug);
}

void Application::update_camera(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera) {
    kinetra::zoom(camera, commands.zoom_steps, commands.debug ? debug_zoom_limits : zoom_limits);
    if (!simulation_.following())
        camera.position += commands.camera_pan * (float(std::min(elapsed, 0.1)) * 20);
    place_camera(camera);
    // Keep floating-point coordinates inside the terrain and spatial-grid limits.
    camera.position.x = std::clamp(camera.position.x, -100000.f, 100000.f);
    camera.position.y = std::clamp(camera.position.y, -100000.f, 100000.f);
}

void Application::apply_pointer(const PointerCommand &command, const kinetra::Camera2D &camera) {
    const auto destination = camera.screen_to_world(command.screen_position);
    switch (command.action) {
    case PointerAction::clear_selection:
        simulation_.clear_selection();
        break;
    case PointerAction::teleport:
        last_action_ =
            simulation_.teleport(destination) ? ActionResult::teleported : ActionResult::teleport_blocked;
        break;
    case PointerAction::target_agents:
        simulation_.target_agents(destination);
        last_action_ = ActionResult::agent_goals_set;
        break;
    case PointerAction::walk:
        if (simulation_.select_or_target(destination))
            break;
        last_action_ = simulation_.walk_to(destination) ? ActionResult::walking : ActionResult::no_route;
        break;
    case PointerAction::walk_player:
        last_action_ = simulation_.walk_to(destination) ? ActionResult::walking : ActionResult::no_route;
        break;
    }
}

void Application::place_camera(kinetra::Camera2D &camera) const {
    simulation_.follow(camera);
    if (camera_target_)
        camera.position = simulation_.bodies().world().body(*camera_target_).position;
}

void Application::stream(kinetra::Camera2D &camera) {
    const kinetra::Vec2 before = simulation_.origin();
    simulation_.stream(camera);
    const kinetra::Vec2 after = simulation_.origin();
    if (after == before)
        return;
    // Both are corners of chunks, so the difference is exact; a zero component keeps its
    // axis, as the simulation's parts do.
    const kinetra::Vec2 offset = before - after;
    if (offset.x != 0)
        camera.position.x += offset.x;
    if (offset.y != 0)
        camera.position.y += offset.y;
    snapshots_.restart(simulation_.bodies().world());
    trails_ = AidTrails{trail_seconds};
}

const kinetra::Trail *Application::trail(kinetra::BodyHandle body) const {
    return trails_.find(body);
}

void Application::update_trails(const FrameCommands &commands) {
    // Simulated seconds of the drawn poses: between the last two ticks by the share of the
    // next, or the last tick itself while paused, when presented_pose() is exact.
    const double time =
        (time_.paused() ? double(ticks_total_) : double(ticks_total_) - 1 + run_.interpolation()) *
        tick_seconds;
    trails_.update(commands.trails ? commands.aids : kinetra::AidedBodies::none, simulation_, time,
                   [this](kinetra::BodyHandle body) { return presented_pose(body).position; });
}

void Application::choose_camera_target(bool ghost) {
    // The ghost camera wins over the lock; without a selected agent the lock waits.
    camera_target_ = camera_locked_ && !ghost ? simulation_.selected_body() : std::nullopt;
    simulation_.set_following(!ghost && !camera_target_);
}

void Application::run_ticks(std::uint64_t steps, const FrameCommands &commands) {
    const auto player = commands.debug && commands.ghost ? PlayerControl{} : commands.player;
    for (std::uint64_t i = 0; i < steps; ++i) {
        // Only the last tick is drawn between, so only it needs snapshots.
        const bool drawn = i == steps - 1;
        if (drawn)
            snapshots_.take_before(simulation_.bodies().world());
        simulation_.update(float(tick_seconds), player);
        ++ticks_total_;
        if (drawn)
            snapshots_.take_after(simulation_.bodies().world());
    }
}

void Application::advance(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera) {
    if (commands.ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    // Only the simulation runs at the UPS, slowed by the speed; the camera keeps real time. No
    // time passes while paused, so resuming cannot replay paused time, and a new rate starts
    // from the last tick. The tick's length stays, so slow motion shows the same ticks in more
    // frames. The clock reads nothing of the world, so it runs before the frame does.
    const double rate = time_.rate(double(commands.ups));
    const bool rate_changed = run_.rate() != rate;
    run_.follow_rate(rate);
    const auto steps = run_.advance(elapsed, commands.tick_limit, time_.mode());
    journal_changes();
    journal_frame(elapsed, steps, commands, camera);
    play(elapsed, steps, commands, camera, run_.resumed() || rate_changed);
}

void Application::play(double elapsed, std::uint64_t steps, const FrameCommands &commands, kinetra::Camera2D &camera,
                       bool fresh) {
    simulation_.set_reciprocal_avoidance(commands.reciprocal_avoidance);
    simulation_.set_passing(commands.passing);
    apply_actions(commands);
    const bool ghost = commands.debug && commands.ghost;
    choose_camera_target(ghost);
    update_camera(elapsed, commands, camera);
    stream(camera);
    if (const auto pointer = world_pointer(commands)) {
        apply_pointer(*pointer, camera);
        // A click may select another agent, end the selection or teleport the player.
        choose_camera_target(ghost);
        place_camera(camera);
        stream(camera);
    }
    // Snapshots from before a pause would draw the first running frames behind the state
    // shown while paused, and those from before a change of rate, which starts the blend from
    // zero, a tick behind; start from the current state instead.
    if (fresh)
        snapshots_.restart(simulation_.bodies().world());
    run_ticks(steps, commands);
    // A frame without a tick, above all a paused one, may have chosen another agent or turned
    // a layer on: the record then follows from the last tick's steering.
    simulation_.refill_record();
    // A tick can let the selected agent go.
    choose_camera_target(ghost);
    place_camera(camera);
    update_trails(commands);
}

Pose Application::presented_pose(kinetra::BodyHandle body) const {
    const auto &world = simulation_.bodies().world();
    // A paused simulation shows the exact state of every body.
    if (time_.paused()) {
        const auto &simulated = world.body(body);
        return {simulated.position, simulated.angle};
    }
    return snapshots_.presented(world, body, float(run_.interpolation()));
}

} // namespace demo
