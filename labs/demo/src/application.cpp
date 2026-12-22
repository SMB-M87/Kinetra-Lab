#include "demo/application.h"
#include "demo/input/picking.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace demo {
namespace {
constexpr kinetra::Vec2 falling_gravity{0, -9.81f};

std::optional<PointerCommand> world_pointer(const FrameCommands &commands) {
    const bool ghost = commands.debug && commands.ghost;
    if (!commands.pointer || (commands.pointer->action == PointerAction::teleport && !ghost))
        return std::nullopt;
    auto pointer = *commands.pointer;
    if (ghost && pointer.action != PointerAction::clear_selection)
        pointer.action = PointerAction::teleport;
    return pointer;
}
}

Application::Application(int agent_count, std::uint32_t seed, Scenario scenario)
    : seed_(seed), simulation_(agent_count, seed, scenario), gravity_(scenario == Scenario::gravity),
      falls_alone_(gravity_) {
    apply_gravity(false);
}

Application::Application(std::uint32_t seed, const SceneLayout &layout, std::string name)
    : seed_(seed), simulation_(layout, seed, std::move(name)), gravity_(layout.props),
      falls_alone_(layout.props) {
    apply_gravity(false);
}

void Application::apply_gravity(bool debug_mode) {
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
    camera.position.x = std::clamp(camera.position.x, -100000.f, 100000.f);
    camera.position.y = std::clamp(camera.position.y, -100000.f, 100000.f);
}

bool Application::select_agent(const kinetra::SceneCamera &eye, kinetra::Vec2 pixel) {
    const auto agent = picked_agent(simulation_, eye, pixel);
    if (agent)
        simulation_.select(*agent);
    return agent.has_value();
}

void Application::apply_pointer(const PointerCommand &command, const kinetra::SceneCamera &eye) {
    const bool flat = eye.view().mode == kinetra::ViewMode::flat;
    const auto destination = eye.ground(command.screen_position);
    switch (command.action) {
    case PointerAction::clear_selection:
        simulation_.clear_selection();
        break;
    case PointerAction::teleport:
        report(simulation_.teleport(destination) ? ActionResult::teleported : ActionResult::teleport_blocked,
               destination);
        break;
    case PointerAction::target_agents:
        simulation_.target_agents(destination);
        report(ActionResult::agent_goals_set, destination);
        break;
    case PointerAction::walk:
        if (flat ? simulation_.select_or_target(destination)
                 : select_agent(eye, command.screen_position) || simulation_.target_selected(destination))
            break;
        report(simulation_.walk_to(destination) ? ActionResult::walking : ActionResult::no_route,
               destination);
        break;
    case PointerAction::walk_player:
        report(simulation_.walk_to(destination) ? ActionResult::walking : ActionResult::no_route,
               destination);
        break;
    }
}

void Application::report(ActionResult result, kinetra::Vec2 at) {
    last_action_ = result;
    action_at_ = at;
    ++actions_;
}

void Application::place_camera(kinetra::Camera2D &camera) const {
    simulation_.follow(camera);
    if (camera_target_)
        camera.position = simulation_.bodies().world().body(*camera_target_).position;
}

void Application::stream(kinetra::Camera2D &camera, const kinetra::SceneView &view) {
    const kinetra::Vec2 before = simulation_.origin();
    if (view.mode == kinetra::ViewMode::flat)
        simulation_.stream(camera);
    else
        simulation_.stream(camera, visible_floor(kinetra::SceneCamera{camera, view}));
    const kinetra::Vec2 after = simulation_.origin();
    if (after == before)
        return;
    const kinetra::Vec2 offset = before - after;
    if (offset.x != 0)
        camera.position.x += offset.x;
    if (offset.y != 0)
        camera.position.y += offset.y;
    action_at_ += offset;
    snapshots_.restart(simulation_.bodies().world());
    trails_ = AidTrails{trail_seconds};
}

const kinetra::Trail *Application::trail(kinetra::BodyHandle body) const {
    return trails_.find(body);
}

void Application::update_trails(const FrameCommands &commands) {
    const double time =
        (time_.paused() ? double(ticks_total_) : double(ticks_total_) - 1 + run_.interpolation()) *
        tick_seconds;
    trails_.update(commands.trails ? commands.aids : kinetra::AidedBodies::none, simulation_, time,
                   [this](kinetra::BodyHandle body) { return presented_pose(body).position; });
}

void Application::choose_camera_target(bool ghost) {
    camera_target_ = camera_locked_ && !ghost ? simulation_.selected_body() : std::nullopt;
    simulation_.set_following(!ghost && !camera_target_);
}

void Application::run_ticks(std::uint64_t steps, const FrameCommands &commands) {
    const auto player = commands.debug && commands.ghost ? PlayerControl{} : commands.player;
    for (std::uint64_t i = 0; i < steps; ++i) {
        const bool drawn = i == steps - 1;
        if (drawn)
            snapshots_.take_before(simulation_.bodies().world());
        simulation_.update(float(tick_seconds), player);
        ++ticks_total_;
        if (drawn)
            snapshots_.take_after(simulation_.bodies().world());
    }
}

void Application::advance(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera,
                          kinetra::SceneView view) {
    if (commands.ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    simulation_.set_reciprocal_avoidance(commands.reciprocal_avoidance);
    simulation_.set_passing(commands.passing);
    apply_actions(commands);
    const bool ghost = commands.debug && commands.ghost;
    choose_camera_target(ghost);
    update_camera(elapsed, commands, camera);
    stream(camera, view);
    if (const auto pointer = world_pointer(commands)) {
        apply_pointer(*pointer, kinetra::SceneCamera{camera, view});
        choose_camera_target(ghost);
        place_camera(camera);
        stream(camera, view);
    }
    const double rate = time_.rate(double(commands.ups));
    const bool rate_changed = run_.rate() != rate;
    run_.follow_rate(rate);
    const auto steps = run_.advance(elapsed, time_.limit(commands.tick_limit), time_.mode());
    time_.ran(steps);
    if (run_.resumed() || rate_changed)
        snapshots_.restart(simulation_.bodies().world());
    run_ticks(steps, commands);
    simulation_.refill_record();
    choose_camera_target(ghost);
    place_camera(camera);
    update_trails(commands);
}

Pose Application::presented_pose(kinetra::BodyHandle body) const {
    const auto &world = simulation_.bodies().world();
    if (time_.paused()) {
        const auto &simulated = world.body(body);
        return {simulated.position, simulated.angle};
    }
    return snapshots_.presented(world, body, float(run_.interpolation()));
}

}
