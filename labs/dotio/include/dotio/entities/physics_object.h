#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
/// A circular body with mass and friction: the player and the enemies. Its held `body` is a
/// controlled Kinetra circle without contact friction or restitution, so contacts push it
/// apart and Kinetra's physics moves and tests it in place.
class PhysicsObject : public MovingObject {
  protected:
    /// Fraction of its speed the body loses per update: 0.2 settles a constant push at five
    /// times the speed it adds per update.
    float friction_;
    /// Kept from the original game; nothing reads it.
    float angular_friction_;

  public:
    /// An inactive body at the origin, with Kinetra's default mass and radius and no friction.
    PhysicsObject();

    /// `mass` is for the contact response between bodies, with no unit beyond its ratio to
    /// other masses; `radius` is in legacy pixels.
    explicit PhysicsObject(float mass, float radius, float friction, float rotational_friction,
                           kinetra::Vec2 position, float direction, bool active);

    /// Adds `force` to the velocity: despite the name it is a change of speed, in legacy
    /// pixels per update. The second argument is ignored; the original game passed half the
    /// mass.
    void apply_force(const kinetra::Vec2 &force, float mass);

    /// Moves over `delta` updates and then loses `friction_` of its speed per update.
    void update(float delta);

    /// Twice the radius, in legacy pixels.
    float get_diameter() const;

    [[nodiscard]] float get_friction() const;

    /// The speed at which a gain of `gain` per update settles under this body's friction, in
    /// the unit of `gain`: every update adds the gain and then takes `friction_` of the speed,
    /// so it stops growing at `gain * (1 - friction_) / friction_`. Zero for a body without
    /// friction, whose speed has no such limit.
    [[nodiscard]] float settling_speed(float gain) const;

    [[nodiscard]] float get_mass() const;
};
} // namespace dotio
