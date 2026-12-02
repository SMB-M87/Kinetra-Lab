#pragma once

#include "dotio/entities/static_object.h"

namespace dotio {
/// An object that moves every update along `body.velocity`, in legacy pixels per update, and
/// turns by `body.angular_velocity`, in radians per update. Time is counted in updates: one
/// update is 1/60 s.
class MovingObject : public StaticObject {
  public:
    explicit MovingObject(kinetra::Vec2 position, float direction, bool active);

    /// An inactive object at the origin.
    MovingObject();

    /// Moves by its velocity over `delta` updates (1 at the 60 Hz step), without friction.
    void update(float delta);
};
} // namespace dotio
