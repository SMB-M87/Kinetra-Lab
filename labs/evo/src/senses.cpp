#include "evo/senses.h"

#include <algorithm>

namespace evo {
namespace {
/// Nearness for a gap between two surfaces: 1 touching, 0 at `reach` and beyond.
float nearness(float gap, float reach) {
    return std::clamp(1 - gap / reach, 0.f, 1.f);
}

/// The objects nearest a sensor, kept sorted by gap as they are offered.
class Nearest {
  public:
    Nearest(const Sensor &sensor, float reach) : sensor_(sensor), reach_(reach) {}

    /// Offers the object at `position`, `gap` from the sensor's surface, moving with
    /// `velocity`, of the kind flag `kind`: kept if it is within reach and nearer than the
    /// farthest kept; of equals the first offered stays ahead.
    void offer(kinetra::Vec2 position, float gap, kinetra::Vec2 velocity, std::size_t kind) {
        if (gap >= reach_ || (count_ == objects::slots && gap >= gaps_[count_ - 1]))
            return;
        std::size_t at = count_ < objects::slots ? count_ : objects::slots - 1;
        while (at > 0 && gaps_[at - 1] > gap) {
            if (at < objects::slots) {
                gaps_[at] = gaps_[at - 1];
                kept_[at] = kept_[at - 1];
            }
            --at;
        }
        const auto offset = position - sensor_.position;
        const auto direction = kinetra::normalized(offset);
        const auto body = to_body(direction, sensor_.facing);
        Object object{};
        object[objects::forward] = body.x;
        object[objects::left] = body.y;
        object[objects::near] = nearness(gap, reach_);
        object[objects::closing] = kinetra::dot(sensor_.velocity - velocity, direction) / sensor_.max_speed;
        object[kind] = 1;
        gaps_[at] = gap;
        kept_[at] = object;
        count_ = count_ < objects::slots ? count_ + 1 : count_;
    }

    const Objects &kept() const { return kept_; }

  private:
    const Sensor &sensor_;
    float reach_;
    std::array<float, objects::slots> gaps_{};
    Objects kept_{};
    std::size_t count_{};
};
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
             std::optional<std::uint32_t> *heard_from, Objects *objects,
             std::span<const kinetra::Vec2> fires) {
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
    // The objects of attention come from what is walked here anyway: the attractor, the
    // neighbors and the fires given, no search of their own (#651).
    Nearest nearest(sensor, reach);
    if (objects && sensor.attractor)
        nearest.offer(*sensor.attractor, kinetra::length(*sensor.attractor - sensor.position), {},
                      objects::food);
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
        if (objects)
            nearest.offer(neighbor.position, gap, neighbor.velocity,
                          neighbor.hunter ? objects::hunter
                                          : (neighbor.kin ? objects::kin : objects::stranger));
        const auto sector = sector_of(to_body(offset, sensor.facing));
        const float near = nearness(gap, reach);
        auto &slot = out[senses::neighbors + sector];
        slot = std::max(slot, near);
        if (neighbor.hunter) {
            auto &danger = out[senses::hunters + sector];
            danger = std::max(danger, near);
        }
    }
    if (objects) {
        for (const auto fire : fires)
            nearest.offer(fire, kinetra::length(fire - sensor.position), {}, objects::fire);
        *objects = nearest.kept();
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
