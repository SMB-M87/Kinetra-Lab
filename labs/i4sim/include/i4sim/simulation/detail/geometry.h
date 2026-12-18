#pragma once
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <cstring>
#include <type_traits>
#include <vector>

namespace i4sim::detail {
kinetra::Segment stop_before(const kinetra::Body &body, kinetra::Aabb area);

struct BodyFields {
    kinetra::Shape shape;
    kinetra::Motion motion;
    kinetra::Vec2 position, velocity, acceleration, half_extents;
    float radius, angle, angular_velocity, mass, restitution, friction;
    std::vector<kinetra::Vec2> vertices;
};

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

inline void assign_valid(kinetra::ValidBody &to, const kinetra::Body &from) {
    static_assert(sizeof(kinetra::Body) == sizeof(BodyFields),
                  "assign_valid() must compare every field of Body");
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

}
