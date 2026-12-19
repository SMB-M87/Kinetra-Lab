#include "dotio/entities/arrow.h"

namespace dotio {
Arrow::Arrow(kinetra::Vec2 start, kinetra::Vec2 start_velocity) : MovingObject(start, 0, false) {
    body.velocity = start_velocity;
}

Arrow::Arrow() : Arrow({}, {}) {
}

void Arrow::update(float delta) {
    MovingObject::update(delta);
}

}
