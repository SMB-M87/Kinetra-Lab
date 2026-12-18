//
// Created by vpack on 2024-04-04.
//

#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
/// The player's bolt: flies at constant velocity until Simulation::update_bolts stops it at a wall,
/// a crate or an enemy.
struct Bolt : MovingObject {
    /// Radius of the visible bolt, in legacy pixels; hits count from its edge.
    static constexpr float radius = 5.f;
    /// A bolt at `position` flying at `velocity` legacy pixels per update; inactive until its
    /// pool slot activates it.
    explicit Bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);

    Bolt();

    void update(float delta);

    /// Writes the pooled object's activity and body to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote. Throws std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);
};
} // namespace dotio
