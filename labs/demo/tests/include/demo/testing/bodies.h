#pragma once

#include <kinetra/simulation/physics.h>

/// Bodies for the arenas Demo's suites build by hand and pass to Scene::arrange().
namespace demo::testing {

/// A fixed box of the given half extents: a wall.
inline kinetra::Body wall(kinetra::Vec2 position, kinetra::Vec2 half_extents) {
    kinetra::Body body;
    body.shape = kinetra::Shape::box;
    body.motion = kinetra::Motion::fixed;
    body.position = position;
    body.half_extents = half_extents;
    return body;
}

/// A controlled disc without friction: the player or an agent. The default radius is an
/// agent's, in world units.
inline kinetra::Body mover(kinetra::Vec2 position, float radius = 0.45f) {
    kinetra::Body body;
    body.motion = kinetra::Motion::controlled;
    body.position = position;
    body.radius = radius;
    body.friction = 0;
    return body;
}

} // namespace demo::testing
