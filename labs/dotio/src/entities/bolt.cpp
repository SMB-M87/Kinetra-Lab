//
// Created by Priory on 3/8/2024.
//

#include "dotio/entities/bolt.h"

namespace dotio {
Bolt::Bolt(kinetra::Vec2 start, kinetra::Vec2 start_velocity) : MovingObject(start, 0, false) {
    body.velocity = start_velocity;
}

Bolt::Bolt() : Bolt({}, {}) {
}

void Bolt::update(float delta) {
    MovingObject::update(delta);
}

} // namespace dotio
