#pragma once
// Geometry helpers shared by the i4sim simulation components. All positions and extents
// are in millimeters in blueprint coordinates.
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <vector>

namespace i4sim::detail {
/// Length of the polyline from `position` through every point of `route`, in order.
float route_remaining(kinetra::Vec2 position, const std::vector<kinetra::Vec2> &route);

/// The side of `area` that faces `body`, as a stop line: the side across the axis on which
/// the body is farther from the area.
kinetra::Segment stop_before(const kinetra::Body &body, kinetra::Aabb area);

/// `to = from`. A mover is a box, whose `vertices` are empty, and assigning an empty vector
/// costs as much as all the other fields, so between two bodies without vertices only the
/// fields are assigned. The tick's snapshot, the stall observation and RIGHT OF WAY's movers
/// copy every body every tick this way.
inline void assign_body(kinetra::Body &to, const kinetra::Body &from) {
    // The fields of kinetra::Body: one it gains changes its size, and must be assigned below.
    struct Fields {
        kinetra::Shape shape;
        kinetra::Motion motion;
        kinetra::Vec2 position, velocity, acceleration, half_extents;
        float radius, angle, angular_velocity, mass, restitution, friction;
        std::vector<kinetra::Vec2> vertices;
    };
    static_assert(sizeof(kinetra::Body) == sizeof(Fields), "assign_body() must assign every field of Body");
    if (!to.vertices.empty() || !from.vertices.empty()) {
        to = from;
        return;
    }
    to.shape = from.shape;
    to.motion = from.motion;
    to.position = from.position;
    to.velocity = from.velocity;
    to.acceleration = from.acceleration;
    to.half_extents = from.half_extents;
    to.radius = from.radius;
    to.angle = from.angle;
    to.angular_velocity = from.angular_velocity;
    to.mass = from.mass;
    to.restitution = from.restitution;
    to.friction = from.friction;
}

} // namespace i4sim::detail
