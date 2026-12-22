#include "demo/input/picking.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/view/solid_picker.h>

#include <algorithm>
#include <vector>

namespace demo {
using namespace kinetra;
namespace {
constexpr float sight_radius = 0.001f;

Vec2 place_met(Body solid, Vec2 from, Vec2 to) {
    Body tip;
    tip.radius = sight_radius;
    tip.position = from;
    tip.velocity = to - from;
    solid.velocity = {};
    solid.angular_velocity = 0;
    const auto met = time_of_impact(tip, solid, 1);
    return met ? lerp(from, to, met->time) : from;
}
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
    const Aabb floor = floor_in_view(eye, solid_height::player);
    const Vec2 reach{farthest_floor, farthest_floor};
    const Vec2 nearest = eye.camera().position - reach, farthest = eye.camera().position + reach;
    return {{std::max(floor.min.x, nearest.x), std::max(floor.min.y, nearest.y)},
            {std::min(floor.max.x, farthest.x), std::min(floor.max.y, farthest.y)}};
}

Pointed pointed_at(const Simulation &simulation, const SceneCamera &eye, Vec2 pixel) {
    const Vec2 floor = eye.ground(pixel);
    if (eye.view().mode == ViewMode::flat)
        return {std::nullopt, floor};
    struct Standing {
        std::optional<BodyHandle> handle;
        Body body;
        float top;
    };
    std::vector<Standing> standing;
    SolidPicker drawn;
    const auto stand = [&](std::optional<BodyHandle> handle, const Body &body, bool is_player) {
        const float top = height_of(body, is_player);
        drawn.shape(convex_shape(body), {0, top});
        standing.push_back({handle, body, top});
    };
    const auto &world = simulation.bodies().world();
    for (const auto handle : world.handles())
        stand(handle, world.body(handle), handle == simulation.bodies().player());
    for (const Body &wall : simulation.unloaded_terrain())
        stand(std::nullopt, wall, false);
    const auto seen = drawn.nearest(eye, pixel);
    if (!seen)
        return {std::nullopt, floor};
    const Standing &solid = standing[*seen];
    return {solid.handle, place_met(solid.body, eye.ground(pixel, solid.top), floor)};
}

}
