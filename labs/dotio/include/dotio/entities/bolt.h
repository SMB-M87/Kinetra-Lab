#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
struct Bolt : MovingObject {
    static constexpr float radius = 5.f;
    explicit Bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);

    Bolt();

    void update(float delta);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);
};
}
