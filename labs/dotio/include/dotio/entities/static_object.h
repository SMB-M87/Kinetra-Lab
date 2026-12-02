#pragma once

#include <kinetra/simulation/physics.h>

namespace dotio {
/// Base of everything the world places: the player, enemies and projectiles. Each holds its
/// `kinetra::Body`, which Kinetra's physics moves and tests in place. Positions are legacy
/// pixels of the resident window (100 per grid cell, +Y down the screen), velocities legacy
/// pixels per update, and angles radians.
class StaticObject {
  public:
    /// Whether this object is alive. Pool slots that are not in use are inactive.
    bool is_active;
    /// The object's physical state: its center in `position` and its orientation in `angle`,
    /// which no rule reads. A projectile keeps the Body defaults for its shape and mass, which
    /// nothing reads either.
    kinetra::Body body;

    explicit StaticObject(kinetra::Vec2 position, float direction, bool active);
};
} // namespace dotio
