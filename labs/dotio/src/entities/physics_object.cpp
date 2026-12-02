#include "dotio/entities/physics_object.h"

namespace dotio {
PhysicsObject::PhysicsObject() : PhysicsObject(1, 0.5f, 0, 0, {}, 0, false) {
}

PhysicsObject::PhysicsObject(const float mass, const float body_radius, const float friction,
                             const float rotational_friction, const kinetra::Vec2 start,
                             const float start_direction, bool active)
    : MovingObject(start, start_direction, active), friction_(friction),
      angular_friction_(rotational_friction) {
    body.radius = body_radius;
    body.mass = mass;
    body.motion = kinetra::Motion::controlled;
    body.friction = 0;
    body.restitution = 0;
}

void PhysicsObject::apply_force(const kinetra::Vec2 &force, const float) {
    // Legacy steering supplies a velocity change, not a force in newtons.
    kinetra::apply_body_impulse(body, force * body.mass, body.position);
}

void PhysicsObject::update(const float delta) {
    kinetra::integrate(body, delta, friction_);
}

float PhysicsObject::get_diameter() const {
    return 2.0f * body.radius;
}

float PhysicsObject::get_friction() const {
    return friction_;
}
float PhysicsObject::settling_speed(const float gain) const {
    return friction_ > 0 ? gain * (1 - friction_) / friction_ : 0.f;
}
float PhysicsObject::get_mass() const {
    return body.mass;
}
} // namespace dotio
