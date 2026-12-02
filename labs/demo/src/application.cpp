#include "demo/application.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace demo {
namespace {
constexpr kinetra::Vec2 falling_gravity{0, -9.81f};

std::vector<Application::Pose> poses(const kinetra::World &world) {
    std::vector<Application::Pose> result;
    result.reserve(world.bodies().size());
    for (const auto &body : world.bodies())
        result.push_back({body.position, body.angle});
    return result;
}
} // namespace

Application::Application(int agent_count, std::uint32_t seed, Scenario scenario)
    : simulation_(agent_count, seed, scenario), gravity_(scenario == Scenario::gravity) {
    apply_gravity(false);
}

void Application::apply_gravity(bool debug_mode) {
    // Debug Mode gates gravity in every scenario but Gravity, whose shapes fall without it.
    const bool falls = gravity_ && (debug_mode || simulation_.scenario() == Scenario::gravity);
    simulation_.set_gravity(falls ? falling_gravity : kinetra::Vec2{});
}

void Application::apply_actions(const FrameCommands &commands) {
    if (commands.toggle_pause)
        paused_ = !paused_;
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

const kinetra::Trail *Application::trail(std::size_t id) const {
    for (const auto &kept : trails_)
        if (kept.body == id)
            return &kept.trail;
    return nullptr;
}

void Application::update_trails(const FrameCommands &commands) {
    if (!commands.trails || commands.aids == AidedBodies::none) {
        trails_.clear();
        return;
    }
    // The bodies aided in this frame, by the key that survives renumbering.
    std::vector<KeptTrail> aided;
    const auto selected = simulation_.selected_body();
    for (const auto &agent : simulation_.population().agents())
        if (commands.aids == AidedBodies::all ? agent.active() : selected && agent.body_id() == *selected)
            aided.push_back({agent.home(), agent.body_id()});
    if (commands.aids == AidedBodies::all)
        aided.push_back({std::nullopt, simulation_.bodies().player()});
    // Simulated seconds of the drawn poses: between the last two ticks by the share of the
    // next, or the last tick itself while paused, when presented_pose() is exact.
    const double time =
        (paused_ ? double(ticks_total_) : double(ticks_total_) - 1 + run_.interpolation()) * tick_seconds;
    for (auto &kept : aided) {
        const auto same = std::find_if(trails_.begin(), trails_.end(), [&](const KeptTrail &old) {
            return old.home.has_value() == kept.home.has_value() &&
                   (!kept.home || length(*old.home - *kept.home) < 0.001f);
        });
        if (same != trails_.end())
            kept.trail = std::move(same->trail);
        // A frame whose share of the next tick is smaller than the last one's, after a
        // backlog was dropped, keeps the trail's time from going back.
        const auto times = kept.trail.times();
        kept.trail.add(times.empty() ? time : std::max(time, times.back()),
                       presented_pose(kept.body).position);
    }
    trails_ = std::move(aided);
}

void Application::tick(const FrameCommands &commands, bool snapshot) {
    if (snapshot)
        before_tick_ = poses(simulation_.bodies().world());
    simulation_.update(float(tick_seconds),
                       commands.debug && commands.ghost ? PlayerControl{} : commands.player);
    ++ticks_total_;
    if (snapshot)
        after_tick_ = poses(simulation_.bodies().world());
}

void Application::advance(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera) {
    if (commands.ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    simulation_.set_reciprocal_avoidance(commands.reciprocal_avoidance);
    simulation_.set_passing(commands.passing);
    apply_actions(commands);
    // The ghost camera wins over the lock; without a selected agent the lock waits.
    const bool ghost = commands.debug && commands.ghost;
    camera_target_ = camera_locked_ && !ghost ? simulation_.selected_body() : std::nullopt;
    simulation_.set_following(!ghost && !camera_target_);
    update_camera(elapsed, commands, camera);
    simulation_.stream(camera);
    if (commands.pointer &&
        (commands.pointer->action != PointerAction::teleport || (commands.debug && commands.ghost))) {
        auto pointer = *commands.pointer;
        if (commands.debug && commands.ghost && pointer.action != PointerAction::clear_selection)
            pointer.action = PointerAction::teleport;
        apply_pointer(pointer, camera);
        // A click may select another agent, end the selection or teleport the player.
        camera_target_ = camera_locked_ && !ghost ? simulation_.selected_body() : std::nullopt;
        simulation_.set_following(!ghost && !camera_target_);
        place_camera(camera);
        simulation_.stream(camera);
    }
    // Only the simulation runs at the UPS; the camera above keeps real time. No time passes
    // while paused, so resuming cannot replay paused time, and a new rate starts from the
    // last tick.
    run_.follow_rate(double(commands.ups));
    const auto mode = !paused_               ? kinetra::RunMode::running
                      : commands.single_step ? kinetra::RunMode::single_tick
                                             : kinetra::RunMode::paused;
    const auto steps = run_.advance(elapsed, commands.tick_limit, mode);
    // Snapshots from before a pause would draw the first running frames behind the state
    // shown while paused; start from the current state instead.
    if (run_.resumed())
        before_tick_ = after_tick_ = poses(simulation_.bodies().world());
    // Only the last tick is drawn between, so only it needs snapshots.
    for (std::uint64_t i = 0; i < steps; ++i)
        tick(commands, i == steps - 1);
    // A tick can renumber the bodies or let the selected agent go.
    camera_target_ = camera_locked_ && !ghost ? simulation_.selected_body() : std::nullopt;
    simulation_.set_following(!ghost && !camera_target_);
    place_camera(camera);
    update_trails(commands);
}

Application::Pose Application::presented_pose(std::size_t id) const {
    const auto &body = simulation_.bodies().world().body(id);
    const Pose exact{body.position, body.angle};
    if (paused_ || id >= after_tick_.size() || id >= before_tick_.size())
        return exact;
    // Anything but the last tick moved this body, or the id now names another body.
    const auto &after = after_tick_[id];
    if (after.position != body.position || after.angle != body.angle)
        return exact;
    const auto blend = float(run_.interpolation());
    const auto &before = before_tick_[id];
    return {kinetra::lerp(before.position, body.position, blend),
            kinetra::lerp_angle(before.angle, body.angle, blend)};
}

} // namespace demo
