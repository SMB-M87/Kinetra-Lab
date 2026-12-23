#include "skatepark/presentation/watch_camera.h"

#include "skatepark/look.h"
#include "skatepark/watch_look.h"

#include <kinetra/simulation/solid3.h>

#include <algorithm>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

struct Room {
    Vec3 low, high;
};

Room room_of(const Park &park, const kinetra::SolidScene &scene, const ParkScene &place) {
    const auto extent = park_extent(park);
    Room room{{extent.min.x, extent.min.y, 0}, {extent.max.x, extent.max.y, 0}};
    for (const auto &part : place.parts)
        for (const auto solid : part) {
            const auto box = kinetra::bounds(scene.solid(solid));
            room.low.z = std::min(room.low.z, box.min.z);
            room.high.z = std::max(room.high.z, box.max.z);
        }
    const Vec3 around{look::room_around, look::room_around, 0};
    return {room.low - around, room.high + around + Vec3{0, 0, look::room_above}};
}

kinetra::SolidScene walled(kinetra::SolidScene scene, const Room &room) {
    const Vec3 middle = (room.low + room.high) / 2, half = (room.high - room.low) / 2;
    constexpr float thick = look::wall_thickness;
    const auto wall = [&](Vec3 at, Vec3 size) {
        scene.insert(kinetra::Solid{kinetra::box_block(size), {at, {}}});
    };
    const Vec3 whole = half + Vec3{2 * thick, 2 * thick, 2 * thick};
    for (const float side : {-1.f, 1.f}) {
        wall({middle.x + side * (half.x + thick), middle.y, middle.z}, {thick, whole.y, whole.z});
        wall({middle.x, middle.y + side * (half.y + thick), middle.z}, {whole.x, thick, whole.z});
    }
    wall({middle.x, middle.y, room.high.z + thick}, {whole.x, whole.y, thick});
    return scene;
}

kinetra::EyeView overview(const Room &room) {
    const float ceiling = room.high.z - look::room_above;
    const Vec3 middle{(room.low.x + room.high.x) / 2, (room.low.y + room.high.y) / 2, ceiling};
    const kinetra::EyeView corner{.place = {room.high.x - look::room_around, room.low.y + look::room_around,
                                            ceiling + look::overview_above}};
    return kinetra::looking_at(corner, middle);
}

kinetra::OrbitSettings drone_settings(Vec2 viewport) {
    return {.distance = look::drone_reach,
            .least_tilt = look::drone_highest,
            .most_tilt = look::drone_lowest,
            .field_of_view = lens_for(look::lens, viewport),
            .feel = {.radius = look::camera_radius,
                     .place_seconds = look::drone_place_seconds,
                     .turn_seconds = look::drone_turn_seconds,
                     .look_seconds = look::drone_look_seconds}};
}

kinetra::FlySettings flying_settings(Vec2 viewport) {
    return {.speed = look::flying_speed,
            .ease_seconds = look::flying_ease_seconds,
            .radius = look::camera_radius,
            .least_tilt = look::flying_lowest_tilt,
            .most_tilt = look::flying_highest_tilt,
            .field_of_view = lens_for(look::lens, viewport)};
}

bool turns_or_zooms(const WatchControls &controls) {
    auto rest = controls;
    rest.next = rest.camera = rest.pause = false;
    return !rest.idle();
}

}

WatchCamera::WatchCamera(const Park &park, const ParkScene &place)
    : scene_(walled(place.scene, room_of(park, place.scene, place))),
      drone_(drone_settings({1, 1}), {0, look::drone_tilt, look::drone_away}),
      flying_(flying_settings({1, 1}), overview(room_of(park, place.scene, place))), seen_(flying_.view()) {
}

void WatchCamera::show(WatchView view) {
    fresh_ = fresh_ || view != view_;
    held_over_ = held_over_ || view != view_;
    view_ = view;
}

void WatchCamera::film_another(const Filmed &filmed, bool calm) {
    if (view_ != WatchView::free)
        take_over(filmed, calm);
}

void WatchCamera::take_over(const Filmed &filmed, bool calm) {
    if (view_ == WatchView::behind)
        behind_.cut(scene_, filmed);
    else {
        const auto wanted = drone_.goal();
        const bool near = kinetra::length(filmed.point - seen_.place) <= look::drone_reach.maximum;
        const bool glides = last_ && near && !calm && drone_.start(scene_, seen_, filmed.point);
        drone_.go({drone_.goal().turn, wanted.tilt, wanted.distance});
        if (!glides)
            drone_.cut(scene_, filmed.point);
    }
    last_ = filmed.point;
}

void WatchCamera::drone(const Filmed &filmed, const WatchControls &controls, double seconds, Vec2 viewport) {
    drone_.set(drone_settings(viewport));
    const auto time = static_cast<float>(seconds);
    const Vec2 steer = (controls.move + controls.look) * (look::steer_turns * time);
    const Vec2 drag = controls.drag * (look::drag_turns / std::min(viewport.x, viewport.y));
    drone_.turn(steer.x - drag.x, -steer.y - drag.y);
    drone_.zoom(controls.zoom +
                (controls.zoom_held + controls.second.y) * look::zoom_steps_each_second * time);
    if (last_ && kinetra::length(filmed.point - *last_) > look::jump)
        drone_.cut(scene_, filmed.point);
    else
        drone_.advance(scene_, filmed.point, seconds);
}

void WatchCamera::fly(const WatchControls &controls, double seconds, Vec2 viewport) {
    flying_.set(flying_settings(viewport));
    const auto time = static_cast<float>(seconds);
    const Vec2 look = (controls.look + controls.second) * (look::steer_turns * time);
    const Vec2 drag = controls.drag * (flying_.view().field_of_view / viewport.y);
    flying_.advance(scene_,
                    {.right = controls.move.x,
                     .ahead = controls.move.y + controls.zoom_held,
                     .turn = drag.x - look.x,
                     .tilt = drag.y + look.y},
                    seconds);
    if (controls.zoom != 0)
        flying_.advance(scene_, {.ahead = controls.zoom > 0 ? 1.f : -1.f},
                        std::abs(controls.zoom) * look::zoom_flies_seconds);
}

void WatchCamera::advance(const std::optional<Filmed> &filmed, const WatchControls &controls, double seconds,
                          bool calm, Vec2 viewport) {
    const bool pushed = turns_or_zooms(controls);
    held_over_ = held_over_ && pushed;
    if (!filmed)
        show(WatchView::free);
    else if (view_ == WatchView::behind && pushed && !held_over_)
        show(WatchView::drone);
    if (std::exchange(fresh_, false)) {
        if (view_ == WatchView::free)
            flying_.start(seen_);
        else
            take_over(*filmed, calm);
    }
    switch (view_) {
    case WatchView::drone:
        drone(*filmed, controls, seconds, viewport);
        seen_ = drone_.view();
        break;
    case WatchView::behind:
        behind_.advance(scene_, *filmed, seconds, calm, viewport);
        seen_ = behind_.view();
        break;
    case WatchView::free:
    case WatchView::count:
        fly(controls, seconds, viewport);
        seen_ = flying_.view();
        break;
    }
    if (filmed)
        last_ = filmed->point;
}

}
