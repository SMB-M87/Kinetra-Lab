#pragma once
// Geometry helpers shared by the i4sim simulation components. All positions and extents
// are in millimeters in blueprint coordinates.
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

namespace i4sim::detail {
/// Length of the polyline from `position` through every point of `route`, in order.
float route_remaining(kinetra::Vec2 position, const std::vector<kinetra::Vec2> &route);

/// The side of `area` that faces `body`, as a stop line: the side across the axis on which
/// the body is farther from the area.
kinetra::Segment stop_before(const kinetra::Body &body, kinetra::Aabb area);

/// The fields of kinetra::Body: one it gains changes its size, which the helpers below that
/// visit every field check.
struct BodyFields {
    kinetra::Shape shape;
    kinetra::Motion motion;
    kinetra::Vec2 position, velocity, acceleration, half_extents;
    float radius, angle, angular_velocity, mass, restitution, friction;
    std::vector<kinetra::Vec2> vertices;
};

/// `to = from`. A mover is a box, whose `vertices` are empty, and assigning an empty vector
/// costs as much as all the other fields, so between two bodies without vertices only the
/// fields are assigned. The tick's snapshot copies every body every tick this way.
inline void assign_body(kinetra::Body &to, const kinetra::Body &from) {
    static_assert(sizeof(kinetra::Body) == sizeof(BodyFields),
                  "assign_body() must assign every field of Body");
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

/// Makes `to` hold `from`, bit for bit; throws as kinetra::validate() does for an invalid
/// `from`, leaving `to` unchanged. From tick to tick a mover's body changes in its position,
/// velocity and acceleration only, so when every other field of `from` has the bits of
/// `to`'s, which validate() accepted, only those three are checked, by
/// kinetra::ValidBody::move_to(); any other body, one with vertices included, is validated
/// in full. RIGHT OF WAY's movers take every body every tick this way, the stall observation
/// every body in a tick in which an episode starts, and the motion step each neighbor of its
/// snapshot and each mover it steers.
inline void assign_valid(kinetra::ValidBody &to, const kinetra::Body &from) {
    static_assert(sizeof(kinetra::Body) == sizeof(BodyFields),
                  "assign_valid() must compare every field of Body");
    // The eight floats from `half_extents` to `friction` follow each other without padding,
    // so one comparison of their bytes tells whether they are the same bit for bit: bits, not
    // values, as -0 equals 0.
    constexpr auto first = offsetof(kinetra::Body, half_extents), last = offsetof(kinetra::Body, vertices);
    static_assert(std::is_standard_layout_v<kinetra::Body>,
                  "assign_valid() takes the offsets of Body's fields");
    static_assert(last - first == 8 * sizeof(float) &&
                      offsetof(kinetra::Body, friction) == last - sizeof(float),
                  "assign_valid() compares the floats from half_extents to friction as one block");
    const auto &held = to.body();
    const bool same = held.shape == from.shape && held.motion == from.motion && held.vertices.empty() &&
                      from.vertices.empty() &&
                      std::memcmp(reinterpret_cast<const char *>(&held) + first,
                                  reinterpret_cast<const char *>(&from) + first, last - first) == 0;
    if (same)
        to.move_to(from.position, from.velocity, from.acceleration);
    else
        to = kinetra::ValidBody(from);
}

} // namespace i4sim::detail
