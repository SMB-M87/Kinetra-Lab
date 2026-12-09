#include "evo/school/dotio_teacher.h"

#include "dotio/application.h"
#include "dotio/navigation/grid.h"
#include "dotio/zoom.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/view/camera.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace evo::school {
namespace {
/// Dotio's ticks between two lessons: a tenth of a second at its 60 ticks per second.
constexpr std::uint64_t window = dotio::Application::real_time_ups / 10;
/// Below this share of the top speed, before and after, an enemy stands and teaches nothing.
constexpr float idle_share = 0.02f;
/// A creature's hunger sense while it watches a teacher, who has none: halfway.
constexpr float school_hunger = 0.5f;

/// What an enemy sensed at the start of a lesson, kept until its end.
struct Pending {
    std::size_t slot;
    std::uint64_t generation;
    Senses senses;
    Objects objects;
    kinetra::Vec2 velocity, facing;
    float limit;
};

/// Dotio's own name of `difficulty`.
dotio::Difficulty difficulty_of(DotioDifficulty difficulty) {
    switch (difficulty) {
    case DotioDifficulty::easy:
        return dotio::Difficulty::easy;
    case DotioDifficulty::medium:
        return dotio::Difficulty::medium;
    case DotioDifficulty::hard:
        return dotio::Difficulty::hard;
    }
    throw std::invalid_argument("Unknown Dotio difficulty");
}

/// A wall cell as the shape sense() takes, mirrored into the lab's axes.
kinetra::ConvexShape wall_shape(int row, int column) {
    const float size = dotio::Grid::cell_size;
    const kinetra::Vec2 low{static_cast<float>(column) * size, static_cast<float>(row) * size};
    const std::array corners{kinetra::flip_y(low), kinetra::flip_y(low + kinetra::Vec2{size, 0}),
                             kinetra::flip_y(low + kinetra::Vec2{size, size}),
                             kinetra::flip_y(low + kinetra::Vec2{0, size})};
    return kinetra::convex_hull(corners);
}

/// What the enemy in `slot` senses, and the objects near it into `objects`: the other enemies
/// are its kin, the player a stranger.
Senses senses_of(dotio::Simulation &game, std::size_t slot, kinetra::Vec2 facing, float top_speed,
                 SenseRange range, Objects &objects) {
    auto &enemies = game.get_enemies();
    auto &enemy = enemies[slot];
    Sensor sensor;
    sensor.position = kinetra::flip_y(enemy.body.position);
    sensor.velocity = kinetra::flip_y(enemy.body.velocity);
    sensor.facing = facing;
    sensor.radius = enemy.body.radius;
    sensor.max_speed = top_speed;
    sensor.hunger = school_hunger;
    if (enemy.route.following() && !enemy.route.route().empty())
        sensor.attractor = kinetra::flip_y(enemy.route.route().front());
    else if (enemy.line_of_sight)
        sensor.attractor = kinetra::flip_y(enemy.target);
    const float reach = range.radii * sensor.radius + sensor.radius;
    std::vector<Neighbor> neighbors;
    for (std::size_t other = 0; other < enemies.get_size(); ++other) {
        const auto &body = enemies[other].body;
        if (other != slot && enemies[other].is_active &&
            kinetra::distance(body.position, enemy.body.position) - body.radius < reach)
            neighbors.push_back({kinetra::flip_y(body.position), body.radius, false, 0, std::nullopt,
                                 kinetra::flip_y(body.velocity), true});
    }
    const auto &player = game.get_player().body;
    if (kinetra::distance(player.position, enemy.body.position) - player.radius < reach)
        neighbors.push_back({kinetra::flip_y(player.position), player.radius, false, 0, std::nullopt,
                             kinetra::flip_y(player.velocity), false});
    // The wall cells whose square can lie within reach.
    std::vector<kinetra::ConvexShape> obstacles;
    const auto low = dotio::Grid::cell_of(enemy.body.position - kinetra::Vec2{reach, reach});
    const auto high = dotio::Grid::cell_of(enemy.body.position + kinetra::Vec2{reach, reach});
    if (low.row >= 0 && high.row >= 0)
        for (int row = low.row; row <= high.row; ++row)
            for (int column = low.column; column <= high.column; ++column)
                if (game.grid().cell(row, column) != 0)
                    obstacles.push_back(wall_shape(row, column));
    return sense(sensor, neighbors, obstacles, range, nullptr, &objects);
}
} // namespace

Lessons watch_dotio(const DotioCourse &course, SenseRange range) {
    if (!(course.seconds > 0) || !std::isfinite(course.seconds))
        throw std::invalid_argument("A course needs a positive number of seconds");
    for (const float factor : {course.speed, course.enemies})
        if (!(factor > 0) || !std::isfinite(factor))
            throw std::invalid_argument("A course's factors must be finite and positive");
    dotio::Application application(course.seed, difficulty_of(course.difficulty));
    auto &balance = application.simulation().settings();
    balance.movement_multiplier =
        std::min(balance.movement_multiplier * course.speed, dotio::max_movement_multiplier);
    balance.active_spawn_limit =
        static_cast<int>(std::lround(static_cast<float>(balance.active_spawn_limit) * course.enemies));
    dotio::validate(balance);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    const auto ticks =
        static_cast<std::uint64_t>(course.seconds * static_cast<double>(dotio::Application::real_time_ups));
    auto &game = application.simulation();
    auto &enemies = game.get_enemies();

    Lessons lessons;
    std::vector<Pending> pending;
    std::vector<kinetra::Vec2> facings(enemies.get_size(), kinetra::Vec2{1, 0});
    for (std::uint64_t tick = 0; tick <= ticks; ++tick) {
        if (tick % window == 0) {
            for (const auto &start : pending) {
                auto &enemy = enemies[start.slot];
                // A slot that was refilled holds another enemy: no lesson.
                if (!enemy.is_active || enemy.frozen || enemy.generation() != start.generation)
                    continue;
                const auto velocity = kinetra::flip_y(enemy.body.velocity);
                const float idle = enemy.settling_speed(start.limit) * idle_share;
                if (kinetra::length(start.velocity) < idle && kinetra::length(velocity) < idle)
                    continue;
                const auto made =
                    to_body((velocity - start.velocity) / static_cast<float>(window), start.facing) /
                    start.limit;
                lessons.push_back({start.senses,
                                   {std::clamp(made.x, -1.f, 1.f), std::clamp(made.y, -1.f, 1.f)},
                                   start.objects});
            }
            pending.clear();
            for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
                auto &enemy = enemies[slot];
                if (!enemy.is_active || enemy.frozen)
                    continue;
                // The largest velocity change of its state per update, and the speed that settles at.
                const float limit = enemy.steering_limit(), top_speed = enemy.settling_speed(limit);
                if (!(limit > 0) || !(top_speed > 0))
                    continue;
                const auto velocity = kinetra::flip_y(enemy.body.velocity);
                facings[slot] = facing(velocity, top_speed, facings[slot]);
                Objects objects;
                const auto senses = senses_of(game, slot, facings[slot], top_speed, range, objects);
                pending.push_back(
                    {slot, enemy.generation(), senses, objects, velocity, facings[slot], limit});
            }
        }
        application.advance(dotio::Application::tick_seconds, {}, camera);
    }
    return lessons;
}

} // namespace evo::school
