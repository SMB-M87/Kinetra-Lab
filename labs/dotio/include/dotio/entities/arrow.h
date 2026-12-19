#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
struct Arrow : MovingObject {
    explicit Arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);

    Arrow();

    void update(float delta);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);
};
}
