//
// Created by Priory on 3/8/2024.
//

#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
/// An enemy's arrow: flies at constant velocity until Simulation::update_arrows stops it at a wall,
/// a crate or the player.
struct Arrow : MovingObject {
    /// An arrow at `position` flying at `velocity` legacy pixels per update; inactive until
    /// its pool slot activates it.
    explicit Arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);

    Arrow();

    void update(float delta);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);
};
} // namespace dotio
