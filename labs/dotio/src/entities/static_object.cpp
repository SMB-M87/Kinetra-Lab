#include "dotio/entities/static_object.h"

namespace dotio {
StaticObject::StaticObject(const kinetra::Vec2 start, const float start_direction, bool active)
    : is_active(active) {
    body.position = start;
    body.angle = start_direction;
}

} // namespace dotio
