#include "skatepark/presentation/ride_camera.h"

#include "skatepark/look.h"

#include <algorithm>

namespace skatepark {
namespace {

kinetra::FollowSettings settings(bool calm, kinetra::Vec2 viewport) {
    return {.back = look::camera_back,
            .above = look::camera_above_board - look::middle,
            .look_ahead = look::camera_ahead,
            .hold_heading_below = look::turns_from_speed,
            .field_of_view = lens_for(look::lens, viewport),
            .field_at_full_speed = lens_for(calm ? look::lens : look::lens_at_speed, viewport),
            .full_speed = look::lens_full_speed,
            .feel = {.radius = look::camera_radius,
                     .place_seconds = look::camera_place_seconds,
                     .turn_seconds = look::camera_turn_seconds,
                     .look_seconds = look::camera_look_seconds}};
}

kinetra::Followed followed(const Filmed &filmed) {
    return {filmed.point, filmed.velocity, kinetra::length(filmed.velocity)};
}

}

float lens_for(float lens, kinetra::Vec2 viewport) {
    const float shape = viewport.x / viewport.y;
    return std::min(lens + look::upright_lens * std::max(0.f, 1 - shape), look::widest_lens);
}

kinetra::EyeCamera eye_camera(const kinetra::EyeView &view, kinetra::Vec2 viewport) {
    return {view, viewport, {.nearest = look::nearest_sight, .farthest = look::farthest_sight}};
}

RideCamera::RideCamera() : camera_(settings(false, {1, 1})) {
}

void RideCamera::cut(const kinetra::SolidScene &scene, const Filmed &filmed) {
    auto facing = followed(filmed);
    facing.heading = kinetra::normalized(filmed.ahead) * (2 * look::turns_from_speed);
    camera_.cut(scene, facing);
    last_ = filmed.point;
    started_ = true;
}

void RideCamera::advance(const kinetra::SolidScene &scene, const Filmed &filmed, double seconds, bool calm,
                         kinetra::Vec2 viewport) {
    camera_.set(settings(calm, viewport));
    if (!started_ || kinetra::length(filmed.point - last_) > look::jump) {
        cut(scene, filmed);
        return;
    }
    camera_.advance(scene, followed(filmed), seconds);
    last_ = filmed.point;
}

}
