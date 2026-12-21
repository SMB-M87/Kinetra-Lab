#include "dotio/ai/wander.h"
#include "dotio/entities/enemy.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/random.h>

#include <array>
#include <cmath>
#include <numbers>
#include <random>

namespace dotio {
namespace {
constexpr float pi = std::numbers::pi_v<float>;

std::array<kinetra::Segment, 3> feelers_at(kinetra::Vec2 position, float heading) {
    const auto feeler = [&](float angle, float cells) {
        return kinetra::Segment{position, position + kinetra::unit_vector(angle) * (cells * Grid::cell_size)};
    };
    return {{feeler(heading, wander_forward_feeler_cells),
             feeler(heading + wander_side_feeler_angle_rad, wander_side_feeler_cells),
             feeler(heading - wander_side_feeler_angle_rad, wander_side_feeler_cells)}};
}

bool blocked(const Grid &grid, const kinetra::Segment &feeler) {
    kinetra::Vec2 hit{};
    return grid.is_intersecting_any_cell(feeler, hit);
}

void turn_to_free_direction(Enemy &enemy) {
    const auto free_at = [&](float heading) {
        return !blocked(enemy.simulation().grid(),
                        feelers_at(enemy.body.position, heading)[wander_forward_feeler]);
    };
    for (const float turn : wander_fan_rad)
        for (const float side : {enemy.wander_side, -enemy.wander_side})
            if (free_at(enemy.wander_heading + side * turn)) {
                enemy.wander_heading += side * turn;
                enemy.wander_side = side;
                return;
            }
    if (free_at(enemy.wander_heading + pi))
        enemy.wander_heading += pi;
}
}

std::array<kinetra::Segment, 3> wander_feelers(const Enemy &enemy) {
    return feelers_at(enemy.body.position, enemy.wander_heading);
}

void randomize_wander(Enemy &enemy) {
    auto &random = enemy.simulation().wander_random();
    enemy.wander_heading = kinetra::uniform_signed_unit(random) * pi;
    enemy.wander_side = kinetra::uniform_signed_unit(random) < 0 ? -1.f : 1.f;
}

void drift_wander_heading(Enemy &enemy) {
    enemy.wander_heading = kinetra::wrapped_angle(
        enemy.wander_heading +
        kinetra::uniform_signed_unit(enemy.simulation().wander_random()) * wander_drift_limit_rad);
}

void steer_wander(Enemy &enemy, const float delta) {
    enemy.route.stop();
    const auto feelers = wander_feelers(enemy);
    const auto &grid = enemy.simulation().grid();
    if (blocked(grid, feelers[wander_forward_feeler])) {
        turn_to_free_direction(enemy);
    } else {
        const bool positive = blocked(grid, feelers[wander_positive_feeler]);
        const bool negative = blocked(grid, feelers[wander_negative_feeler]);
        if (positive != negative) {
            enemy.wander_side = positive ? -1.f : 1.f;
            enemy.wander_heading += enemy.wander_side * wander_side_turn_rad_per_update * delta;
        }
    }
    enemy.wander_heading = kinetra::wrapped_angle(enemy.wander_heading);
    auto &world = enemy.simulation();
    const kinetra::Vec2 force =
        kinetra::unit_vector(enemy.wander_heading) * world.enemy_tuning().wander_force;
    enemy.apply_force(force * (delta * world.difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}
}
