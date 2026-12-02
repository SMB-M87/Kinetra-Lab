#include "dotio/entities/moving_object.h"

namespace dotio {
MovingObject::MovingObject(const kinetra::Vec2 start, const float start_direction, bool active)
    : StaticObject(start, start_direction, active) {
}

MovingObject::MovingObject() : MovingObject({}, 0.0f, false) {
}

void MovingObject::update(const float delta) {
    kinetra::integrate(body, delta);
}
} // namespace dotio
