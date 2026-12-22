#include "i4sim/control/view_control.h"

#include <algorithm>

namespace i4sim {
namespace {
constexpr float fit_reserved_height = 120, fit_fill = 0.9f;
}

void ViewControl::frame_scene_now(kinetra::Camera2D &camera, Vec2 floor, kinetra::SceneView view,
                                  float tallest) {
    fit_later();
    update_camera(camera, floor, view, tallest);
    camera_locked_ = false;
}

void ViewControl::update_camera(kinetra::Camera2D &camera, Vec2 floor, kinetra::SceneView view,
                                float tallest) {
    if (!fit_pending_)
        return;
    if (view.mode == kinetra::ViewMode::flat) {
        camera.position = flip_y(floor / 2);
        camera.pixels_per_unit =
            std::min(camera.viewport.x / floor.x, (camera.viewport.y - fit_reserved_height) / floor.y) *
            fit_fill;
    } else {
        const Vec2 room = (camera.viewport - Vec2{0, fit_reserved_height}) * fit_fill;
        const kinetra::Aabb drawn{{0, -floor.y}, {floor.x, 0}};
        camera =
            fitted(kinetra::SceneCamera{camera, view}, drawn, tallest, {(camera.viewport - room) / 2, room});
    }
    camera.pixels_per_unit = std::max(camera.pixels_per_unit, zoom_limits.minimum);
    fit_pending_ = false;
}

void ViewControl::move_camera(kinetra::Camera2D &camera, float wheel_steps, Vec2 drag, Vec2 pointer,
                              kinetra::SceneView view) {
    kinetra::zoom(camera, wheel_steps + zoom_.take_steps(), zoom_limits);
    zoom_.observe(camera);
    if (drag == Vec2{})
        return;
    camera_locked_ = false;
    const kinetra::SceneCamera eye{camera, view};
    const Vec2 from = view.mode == kinetra::ViewMode::flat ? Vec2{} : pointer - drag;
    camera.position += eye.ground(from) - eye.ground(from + drag);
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
    const double time = simulation.shown_time();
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
}
