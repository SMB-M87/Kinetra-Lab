#include "i4sim/control/view_control.h"

#include <algorithm>

namespace i4sim {
namespace {
/// Screen height the fit keeps free for the toolbar and the HUD lines, in pixels, and the
/// share of the remaining viewport the floor fills.
constexpr float fit_reserved_height = 120, fit_fill = 0.9f;
/// Camera pan speed in screen pixels per second, so panning feels the same at every zoom.
constexpr float pan_speed = 400;
/// Longest frame time that still moves the camera its full distance, in seconds: after a
/// hitch the view does not jump.
constexpr double longest_pan_frame = 0.1;
} // namespace

void ViewControl::frame_scene_now(kinetra::Camera2D &camera, Vec2 floor) {
    fit_later();
    update_camera(camera, floor);
    camera_locked_ = false;
}

void ViewControl::update_camera(kinetra::Camera2D &camera, Vec2 floor) {
    if (!fit_pending_)
        return;
    camera.position = flip_y(floor / 2);
    camera.pixels_per_unit =
        std::min(camera.viewport.x / floor.x, (camera.viewport.y - fit_reserved_height) / floor.y) * fit_fill;
    camera.pixels_per_unit = std::max(camera.pixels_per_unit, zoom_limits.minimum);
    fit_pending_ = false;
}

void ViewControl::move_camera(kinetra::Camera2D &camera, float wheel_steps, Vec2 pan, double elapsed) {
    kinetra::zoom(camera, wheel_steps + zoom_.take_steps(), zoom_limits);
    zoom_.observe(camera);
    // Panning by hand takes the camera back from LOCKED.
    if (pan != Vec2{})
        camera_locked_ = false;
    camera.position += pan * kinetra::pan_step(camera, elapsed, pan_speed, longest_pan_frame);
}

void ViewControl::follow_selected(kinetra::Camera2D &camera, const Simulation &simulation) const {
    if (!camera_locked_ || !selected_mover_ || *selected_mover_ >= simulation.fleet().movers.size())
        return;
    const auto &mover = simulation.fleet().movers[*selected_mover_];
    camera.position =
        flip_y(lerp(mover.previous_position, mover.body.position, float(simulation.interpolation())));
}

kinetra::AidedBodies ViewControl::aided_movers(bool debug_mode) const {
    if (!debug_mode || !layers_.selected(Layer::aids))
        return kinetra::AidedBodies::none;
    return layers_.selected(Layer::all_movers) ? kinetra::AidedBodies::all : kinetra::AidedBodies::selected;
}

void ViewControl::update_trails(const Simulation &simulation, bool debug_mode) {
    const auto aided = aided_movers(debug_mode);
    const auto &movers = simulation.fleet().movers;
    if (aided == kinetra::AidedBodies::none || !layers_.selected(Layer::trail)) {
        trails_.clear();
        return;
    }
    trails_.resize(movers.size());
    // Drawn between the last two ticks: one tick back and the share of the next, or the last
    // tick itself while the scene stands (interpolation() is one then).
    const double time = (double(simulation.ticks()) - 1 + simulation.interpolation()) /
                        simulation.motion_settings().steps_per_second;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        if (aided == kinetra::AidedBodies::selected && selected_mover_ != i) {
            trails_[i].reset();
            continue;
        }
        auto &trail = trails_[i];
        if (!trail)
            trail.emplace(trail_seconds);
        trail->add(time, lerp(movers[i].previous_position, movers[i].body.position,
                              float(simulation.interpolation())));
    }
}
} // namespace i4sim
