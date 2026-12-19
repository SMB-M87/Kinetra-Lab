#pragma once

#include "dotio/entities/moving_object.h"

namespace dotio {
class PhysicsObject : public MovingObject {
  protected:
    float friction_;
    float angular_friction_;

  public:
    PhysicsObject();

    explicit PhysicsObject(float mass, float radius, float friction, float rotational_friction,
                           kinetra::Vec2 position, float direction, bool active);

    void apply_force(const kinetra::Vec2 &force, float mass);

    void update(float delta);

    float get_diameter() const;

    [[nodiscard]] float get_friction() const;

    [[nodiscard]] float settling_speed(float gain) const;

    [[nodiscard]] float get_mass() const;
};
}
