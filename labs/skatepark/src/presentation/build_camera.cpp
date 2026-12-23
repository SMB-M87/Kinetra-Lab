#include "skatepark/presentation/build_camera.h"

#include "skatepark/look.h"
#include "skatepark/parts.h"

#include <array>
#include <cmath>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

constexpr float above_everything = 100, over_the_floor = 0.6f, grazing = -0.08f;
constexpr float least_tilt = 0.2f, most_tilt = 1.4f;

kinetra::OrbitSettings settings(float lens) {
    return {.distance = {look::build_near, look::build_far},
            .least_tilt = least_tilt,
            .most_tilt = most_tilt,
            .field_of_view = lens,
            .feel = {.radius = look::camera_radius,
                     .place_seconds = look::camera_place_seconds,
                     .turn_seconds = look::camera_place_seconds,
                     .look_seconds = look::camera_look_seconds}};
}

Vec2 along_an_axis(Vec3 direction) {
    if (std::abs(direction.x) > std::abs(direction.y))
        return {std::copysign(1.f, direction.x), 0};
    return {0, std::copysign(1.f, direction.y)};
}

std::optional<Vec2> at_height_of(const kinetra::Ray3 &ray, float height) {
    if (ray.direction.z > grazing)
        return std::nullopt;
    const Vec3 at = ray.origin + ray.direction * ((height - ray.origin.z) / ray.direction.z);
    return Vec2{at.x, at.y};
}

}

BuildCamera::BuildCamera()
    : orbit_(settings(look::build_lens), {.tilt = look::build_tilt, .distance = look::build_middle}) {
}

Vec3 BuildCamera::point(const kinetra::SolidScene &scene) const {
    const auto floor =
        scene.cast({kinetra::at_height(at_, above_everything), {0, 0, -1}}, 2 * above_everything);
    return kinetra::at_height(at_, (floor ? floor->point().z : 0) + over_the_floor);
}

void BuildCamera::enter(const kinetra::SolidScene &scene, const kinetra::EyeView &from, Vec2 at, bool calm) {
    at_ = at;
    const float distance = orbit_.goal().distance;
    orbit_.start(scene, from, point(scene));
    orbit_.go({.turn = from.turn, .tilt = look::build_tilt, .distance = distance});
    if (calm)
        orbit_.cut(scene, point(scene));
}

void BuildCamera::advance(const kinetra::SolidScene &scene, double seconds, Vec2 viewport) {
    orbit_.set(settings(viewport.y > viewport.x ? look::build_upright_lens : look::build_lens));
    orbit_.advance(scene, point(scene), seconds);
}

void BuildCamera::turn_on() {
    orbit_.turn(kinetra::EyeView::level / 2, 0);
}

void BuildCamera::next_distance() {
    constexpr std::array distances{look::build_near, look::build_middle, look::build_far};
    constexpr float further = 1.1f;
    auto place = orbit_.goal();
    const float now = place.distance;
    place.distance = distances.front();
    for (const float each : distances)
        if (each > now * further) {
            place.distance = each;
            break;
        }
    orbit_.go(place);
}

Vec2 BuildCamera::on_floor(Vec2 direction) const {
    const Vec2 ahead = along_an_axis(eye({1, 1}).ahead());
    return ahead * direction.y - kinetra::perpendicular(ahead) * direction.x;
}

std::optional<Vec2> BuildCamera::dragged(Vec2 from, Vec2 to, float height, Vec2 viewport) const {
    const auto seen = eye(viewport);
    const auto before = at_height_of(seen.ray(from), height), after = at_height_of(seen.ray(to), height);
    if (!before || !after)
        return std::nullopt;
    return *after - *before;
}

kinetra::EyeCamera BuildCamera::eye(Vec2 viewport) const {
    return {orbit_.view(), viewport, {look::nearest_sight, look::farthest_sight}};
}

}
