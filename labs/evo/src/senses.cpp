#include "evo/senses.h"

#include <algorithm>

namespace evo {
namespace {
/// Nearness for a gap between two surfaces: 1 touching, 0 at `reach` and beyond.
float nearness(float gap, float reach) {
    return std::clamp(1 - gap / reach, 0.f, 1.f);
}
} // namespace

kinetra::Vec2 facing(kinetra::Vec2 velocity, float max_speed, kinetra::Vec2 previous) {
    constexpr float moving_share = 0.05f;
    const float speed = kinetra::length(velocity);
    return speed > max_speed * moving_share ? velocity / speed : previous;
}

kinetra::Vec2 to_body(kinetra::Vec2 world, kinetra::Vec2 facing) {
    return {kinetra::dot(world, facing), kinetra::cross(facing, world)};
}

kinetra::Vec2 to_world(kinetra::Vec2 body, kinetra::Vec2 facing) {
    return facing * body.x + kinetra::perpendicular(facing) * body.y;
}

std::size_t sector_of(kinetra::Vec2 direction) {
    // The octant from signs and a comparison of magnitudes: no angle is computed.
    const float x = direction.x, y = direction.y;
    const bool steep = (y < 0 ? -y : y) > (x < 0 ? -x : x);
    if (y >= 0) {
        if (x >= 0)
            return steep ? 1 : 0;
        return steep ? 2 : 3;
    }
    if (x < 0)
        return steep ? 5 : 4;
    return steep ? 6 : 7;
}

Senses sense(const Sensor &sensor, std::span<const Neighbor> neighbors,
             std::span<const kinetra::ConvexShape> obstacles, SenseRange range,
             std::optional<std::uint32_t> *heard_from) {
    Senses out{};
    if (heard_from)
        heard_from->reset();
    const float reach = range.radii * sensor.radius;
    if (sensor.attractor) {
        const auto offset = *sensor.attractor - sensor.position;
        const auto direction = to_body(kinetra::normalized(offset), sensor.facing);
        out[senses::attractor_forward] = direction.x;
        out[senses::attractor_left] = direction.y;
        out[senses::attractor_near] = nearness(kinetra::length(offset), reach);
    }
    out[senses::speed] = kinetra::length(sensor.velocity) / sensor.max_speed;
    out[senses::hunger] = sensor.hunger;
    const float hearing = range.hearing_radii * sensor.radius;
    float loudest = 0;
    for (const auto &neighbor : neighbors) {
        const auto offset = neighbor.position - sensor.position;
        const float gap = kinetra::length(offset) - neighbor.radius - sensor.radius;
        if (neighbor.call > 0 && gap < hearing) {
            const float loud = neighbor.call * nearness(gap, hearing);
            if (loud > loudest) {
                loudest = loud;
                const auto direction = to_body(kinetra::normalized(offset), sensor.facing);
                out[senses::heard_forward] = direction.x;
                out[senses::heard_left] = direction.y;
                out[senses::heard_loud] = loud;
                if (heard_from)
                    *heard_from = neighbor.id;
            }
        }
        if (gap >= reach)
            continue;
        const auto sector = sector_of(to_body(offset, sensor.facing));
        const float near = nearness(gap, reach);
        auto &slot = out[senses::neighbors + sector];
        slot = std::max(slot, near);
        if (neighbor.hunter) {
            auto &danger = out[senses::hunters + sector];
            danger = std::max(danger, near);
        }
    }
    if (obstacles.empty())
        return out;
    // A shape holds room for 128 points, over a kilobyte: one kept per thread is written
    // instead of a new one cleared for every call (#649). Only its first point counts.
    thread_local kinetra::ConvexShape self;
    self.points[0] = sensor.position;
    self.count = 1;
    self.radius = sensor.radius;
    for (const auto &obstacle : obstacles) {
        const auto found = kinetra::distance(self, obstacle);
        if (found.distance >= reach)
            continue;
        // Overlapping shapes have no nearest point to go by: take the obstacle's first core
        // point then, which for a round rock is its center.
        const auto toward = found.overlap ? obstacle.points[0] : found.point_b;
        auto &slot = out[senses::obstacles + sector_of(to_body(toward - sensor.position, sensor.facing))];
        slot = std::max(slot, nearness(found.distance, reach));
    }
    return out;
}

} // namespace evo
