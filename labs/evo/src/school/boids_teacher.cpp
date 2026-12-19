#include "evo/school/boids_teacher.h"

#include <kinetra/simulation/flocking.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace evo::school {
namespace {
constexpr int ticks_per_second = 60, window = ticks_per_second / 10;
constexpr float arena_side = 60, wall_thickness = 1;
constexpr float boid_radius = 0.5f, top_speed = 4, top_acceleration = 8;
constexpr float flock_radius = 5, separation_radius = 1.5f;
constexpr float wall_margin = 4;
constexpr float start_spread = 3, start_speed_share = 0.5f;
constexpr float idle_share = 0.02f;
constexpr float school_hunger = 0.5f;

struct Boid {
    kinetra::Vec2 position, velocity, facing{1, 0};
};

struct Pending {
    Senses senses;
    Objects objects;
    kinetra::Vec2 velocity, facing;
};

kinetra::Vec2 unit_drawn(std::mt19937 &random) {
    while (true) {
        const kinetra::Vec2 drawn{kinetra::uniform_signed_unit(random), kinetra::uniform_signed_unit(random)};
        const float squared = kinetra::dot(drawn, drawn);
        if (squared > 0.01f && squared <= 1)
            return kinetra::normalized(drawn);
    }
}

std::array<kinetra::ConvexShape, 4> walls() {
    const auto box = [](kinetra::Vec2 low, kinetra::Vec2 high) {
        const std::array corners{low, kinetra::Vec2{high.x, low.y}, high, kinetra::Vec2{low.x, high.y}};
        return kinetra::convex_hull(corners);
    };
    const float out = -wall_thickness, far = arena_side + wall_thickness;
    return {box({out, out}, {far, 0}), box({out, arena_side}, {far, far}), box({out, 0}, {0, arena_side}),
            box({arena_side, 0}, {far, arena_side})};
}

std::vector<Boid> scattered(const BoidsCourse &course) {
    std::mt19937 random(course.seed);
    std::vector<Boid> boids;
    for (int flock = 0; flock < course.flocks; ++flock) {
        const kinetra::Vec2 place{
            wall_margin + kinetra::uniform_unit(random) * (arena_side - 2 * wall_margin),
            wall_margin + kinetra::uniform_unit(random) * (arena_side - 2 * wall_margin)};
        const auto heading = unit_drawn(random);
        for (int boid = 0; boid < course.boids; ++boid) {
            const auto direction = unit_drawn(random);
            const float spread = start_spread * kinetra::uniform_unit(random);
            boids.push_back({place + direction * spread, heading * (top_speed * start_speed_share), heading});
        }
    }
    return boids;
}

void tick(std::vector<Boid> &boids, std::vector<kinetra::FlockMate> &mates, float dt) {
    static constexpr kinetra::FlockSettings settings{.radius = flock_radius,
                                                     .separation_radius = separation_radius,
                                                     .max_speed = top_speed,
                                                     .max_acceleration = top_acceleration};
    static constexpr kinetra::Aabb arena{{0, 0}, {arena_side, arena_side}};
    mates.clear();
    for (const auto &boid : boids)
        mates.push_back({boid.position, boid.velocity});
    std::vector<kinetra::Vec2> accelerations(boids.size());
    for (std::size_t index = 0; index < boids.size(); ++index) {
        const auto &boid = boids[index];
        const auto flocking = kinetra::flock_forces(boid.position, boid.velocity, mates, settings);
        const auto inside =
            kinetra::contain(boid.position, boid.velocity, arena, wall_margin, top_speed, top_acceleration);
        accelerations[index] = kinetra::limited(flocking.acceleration + inside, top_acceleration);
    }
    for (std::size_t index = 0; index < boids.size(); ++index) {
        auto &boid = boids[index];
        boid.velocity = kinetra::limited(boid.velocity + accelerations[index] * dt, top_speed);
        boid.position += boid.velocity * dt;
    }
}

Senses senses_of(const std::vector<Boid> &boids, std::size_t index,
                 std::span<const kinetra::ConvexShape> walls, SenseRange range, Objects &objects) {
    const auto &boid = boids[index];
    Sensor sensor;
    sensor.position = boid.position;
    sensor.velocity = boid.velocity;
    sensor.facing = boid.facing;
    sensor.radius = boid_radius;
    sensor.max_speed = top_speed;
    sensor.hunger = school_hunger;
    const float reach = range.radii * boid_radius + boid_radius;
    std::vector<Neighbor> neighbors;
    for (std::size_t other = 0; other < boids.size(); ++other)
        if (other != index && kinetra::distance(boids[other].position, boid.position) - boid_radius < reach)
            neighbors.push_back(
                {boids[other].position, boid_radius, false, 0, std::nullopt, boids[other].velocity, true});
    return sense(sensor, neighbors, walls, range, nullptr, &objects);
}
}

Lessons watch_boids(const BoidsCourse &course, SenseRange range) {
    if (!(course.seconds > 0) || !std::isfinite(course.seconds))
        throw std::invalid_argument("A course of flocks needs a positive number of seconds");
    if (course.flocks < 1 || course.boids < 1 || course.flocks > boids_limit / course.boids)
        throw std::invalid_argument("A course of flocks needs 1 to " + std::to_string(boids_limit) +
                                    " boids in at least one flock");
    const float dt = 1.f / static_cast<float>(ticks_per_second);
    const float window_seconds = static_cast<float>(window) * dt;
    const auto ticks = static_cast<long long>(course.seconds * ticks_per_second);
    const auto arena_walls = walls();
    auto boids = scattered(course);
    std::vector<kinetra::FlockMate> mates;
    std::vector<Pending> pending;
    Lessons lessons;
    for (long long count = 0; count <= ticks; ++count) {
        if (count % window == 0) {
            for (std::size_t index = 0; index < pending.size(); ++index) {
                const auto &start = pending[index];
                const auto velocity = boids[index].velocity;
                const float idle = top_speed * idle_share;
                if (kinetra::length(start.velocity) < idle && kinetra::length(velocity) < idle)
                    continue;
                const auto made =
                    to_body((velocity - start.velocity) / window_seconds, start.facing) / top_acceleration;
                lessons.push_back({start.senses,
                                   {std::clamp(made.x, -1.f, 1.f), std::clamp(made.y, -1.f, 1.f)},
                                   start.objects});
            }
            pending.clear();
            for (std::size_t index = 0; index < boids.size(); ++index) {
                auto &boid = boids[index];
                boid.facing = facing(boid.velocity, top_speed, boid.facing);
                Objects objects;
                const auto senses = senses_of(boids, index, arena_walls, range, objects);
                pending.push_back({senses, objects, boid.velocity, boid.facing});
            }
        }
        tick(boids, mates, dt);
    }
    return lessons;
}

}
