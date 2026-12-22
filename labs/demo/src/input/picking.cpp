#include "demo/input/picking.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math3.h>

#include <algorithm>

namespace demo {
using namespace kinetra;
namespace {
constexpr float sight_radius = 0.001f;
}

float height_of(const Body &body, bool is_player) {
    if (is_player)
        return solid_height::player;
    switch (body.motion) {
    case Motion::fixed:
        return solid_height::fixed;
    case Motion::controlled:
        return solid_height::agent;
    case Motion::dynamic:
        break;
    }
    return solid_height::loose;
}

Aabb visible_floor(const SceneCamera &eye) {
    const Vec2 window = eye.camera().viewport;
    const auto seen_at = [&](Vec2 pixel) {
        const Vec2 point = eye.ground(pixel);
        return Aabb{point, point};
    };
    const Aabb floor = seen_at({})
                           .merged(seen_at({window.x, 0}))
                           .merged(seen_at({0, window.y}))
                           .merged(seen_at(window))
                           .expanded({solid_height::player, solid_height::player});
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

Pointed pointed_at(const Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    const Vec2 floor = eye.ground(pixel);
    if (eye.view().mode == ViewMode::flat)
        return {std::nullopt, floor};
    const Ray3 sight = eye.ray(eye.screen(at_height(floor, 0)).value_or(pixel));
    const auto &world = simulation.bodies().world();
    struct Hit {
        std::optional<BodyHandle> body;
        Vec2 at;
        float height, off_center;
    };
    std::optional<Hit> nearest;
    const auto meet = [&](std::optional<BodyHandle> body, Body solid, float top) {
        const Vec3 entered = sight.at((top - sight.origin.z) / sight.direction.z);
        Body tip;
        tip.radius = sight_radius;
        tip.position = {entered.x, entered.y};
        tip.velocity = floor - tip.position;
        if (!bounds(tip).merged(Aabb{floor, floor}).overlaps(bounds(solid)))
            return;
        solid.velocity = {};
        solid.angular_velocity = 0;
        const auto met = time_of_impact(tip, solid, 1);
        if (!met)
            return;
        const Hit hit{body, lerp(tip.position, floor, met->time), top * (1 - met->time),
                      distance(tip.position, solid.position)};
        if (!nearest || hit.height > nearest->height ||
            (hit.height == nearest->height && hit.off_center < nearest->off_center))
            nearest = hit;
    };
    for (const auto handle : world.handles()) {
        const Body &solid = world.body(handle);
        meet(handle, solid, height_of(solid, handle == simulation.bodies().player()));
    }
    for (const Body &wall : simulation.unloaded_terrain())
        meet(std::nullopt, wall, height_of(wall, false));
    return nearest ? Pointed{nearest->body, nearest->at} : Pointed{std::nullopt, floor};
}

}
