#include "dotio/ai/state.h"
#include "dotio/ai/fuzzy.h"
#include "dotio/ai/wander.h"
#include "dotio/entities/enemy.h"
#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/random.h>

#include <cmath>
#include <numbers>
#include <optional>

namespace dotio {
namespace {
constexpr float waypoint_reach_cells = 0.666f;
constexpr float shelter_reach_cells = 0.1f;
constexpr float pursuit_lookahead_cells = 1;

std::optional<kinetra::Vec2> steering_point(Enemy &enemy, float reach, float delta) {
    auto &route = enemy.route;
    if (!route.following() || !kinetra::finite(enemy.body.position))
        return std::nullopt;
    const auto &world = enemy.simulation();
    return steer_along(route, enemy.body.position, delta,
                       {reach, world.enemy_tuning().paths.pursuit, pursuit_lookahead_cells * Grid::cell_size,
                        clear_way(world.grid(), enemy.body.radius)});
}

void accelerate_toward(Enemy &enemy, kinetra::Vec2 point, float force, float delta) {
    if (point == enemy.body.position)
        return;
    const kinetra::Vec2 acceleration = kinetra::normalized(point - enemy.body.position) * force;
    enemy.apply_force(acceleration * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

kinetra::Vec2 aimed_arrow(const Enemy &enemy, float arrow_speed, float prediction) {
    const kinetra::Vec2 heading{arrow_speed, 0.0f};
    const float lead =
        kinetra::lead_angle(kinetra::length(enemy.target_velocity), arrow_speed,
                            kinetra::signed_angle(enemy.target_velocity, enemy.body.position - enemy.target));
    return kinetra::rotated(heading, kinetra::signed_angle(heading, enemy.target - enemy.body.position) +
                                         prediction * lead);
}

void shoot(Enemy &enemy) {
    enemy.weapon().fire();
    const auto &settings = enemy.simulation().difficulty_settings();
    enemy.simulation().add_arrow(enemy.body.position,
                                 aimed_arrow(enemy, settings.projectile_speed, settings.prediction));
}

void follow_target(Enemy &enemy) {
    const auto via = enemy.pursuit_goal ? std::optional(Grid::cell_of(*enemy.pursuit_goal)) : std::nullopt;
    if (enemy.route.following() && Grid::cell_of(*enemy.route.goal()) == Grid::cell_of(enemy.target) &&
        (!via || enemy.route_via == via))
        return;
    const auto &grid = enemy.simulation().grid();
    auto route = plan_route(grid, enemy.body.position, enemy.pursuit_goal.value_or(enemy.target));
    if (route.empty())
        return;
    route = enemy.smoothed(std::move(route));
    if (via) {
        auto rest = plan_route(grid, *enemy.pursuit_goal, enemy.target);
        if (rest.empty())
            return;
        rest = enemy.smoothed(*enemy.pursuit_goal, std::move(rest));
        route.insert(route.end(), rest.begin(), rest.end());
    }
    enemy.route_via = via;
    enemy.route.follow(std::move(route));
}
}

void Wander::execute(Enemy &enemy, const float delta) const {
    if (enemy.simulation().enemy_tuning().wander == WanderMode::steering) {
        steer_wander(enemy, delta);
        return;
    }
    const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells, delta);
    if (!point)
        return;
    const float angle =
        kinetra::uniform_unit(enemy.simulation().behavior_random()) * 2 * std::numbers::pi_v<float>;
    const kinetra::Vec2 displacement{Grid::cell_size * kinetra::cos(angle),
                                     Grid::cell_size * 0.4f * kinetra::sin(angle)};
    const kinetra::Vec2 force = kinetra::normalized(*point + displacement - enemy.body.position) *
                                enemy.simulation().enemy_tuning().wander_force;
    enemy.apply_force(force * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

void Wander::decide(Enemy &enemy) {
    if (enemy.line_of_sight) {
        enemy.route.stop();
        enemy.enter<Attack>();
        return;
    }

    if (enemy.simulation().enemy_tuning().wander == WanderMode::steering) {
        drift_wander_heading(enemy);
        return;
    }

    if (!enemy.route.following()) {
        if (const auto cell = Grid::cell_of(enemy.body.position); cell.row >= 0) {
            auto &world = enemy.simulation();
            const auto goal = world.grid().generate_grid_entry(cell, world.behavior_random());
            enemy.route.follow(
                enemy.smoothed(plan_route(world.grid(), enemy.body.position, Grid::center_of(goal))));
        }
    }
}

void Attack::execute(Enemy &enemy, const float delta) const {
    bool boundary = sqrt(pow(enemy.body.position.x - enemy.target.x, 2) +
                         pow(enemy.body.position.y - enemy.target.y, 2)) <
                    (dotio::Grid::cell_size * (enemy.fear * (enemy.weapon().used_ratio())) +
                     dotio::Grid::cell_size * 0.5f);

    kinetra::Vec2 force = {kinetra::normalized(boundary ? enemy.body.position - enemy.target
                                                        : enemy.target - enemy.body.position) *
                           enemy.simulation().enemy_tuning().attack_force};

    enemy.apply_force(force * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

void Attack::decide(Enemy &enemy) {
    if (enemy.hits_remaining == 1 &&
        dotio::Fuzzy::evaluate(enemy.distance(), enemy.fear,
                               static_cast<float>(enemy.weapon().arrows_fired()))) {
        enemy.enter<Kamikaze>();
        return;
    }
    if (enemy.weapon().empty()) {
        enemy.enter<Recover>();
        return;
    }
    if (!enemy.line_of_sight) {
        enemy.enter<Pursue>();
        return;
    }

    if (enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        shoot(enemy);
    }
}

void Pursue::execute(Enemy &enemy, const float delta) const {
    if (const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells, delta))
        accelerate_toward(enemy, *point, enemy.simulation().enemy_tuning().pursue_force, delta);
}

void Pursue::decide(Enemy &enemy) {
    if (enemy.line_of_sight) {
        enemy.route.stop();
        enemy.enter<Attack>();
        return;
    }
    if (exhausted(enemy.simulation().difficulty_settings())) {
        enemy.route.stop();
        enemy.enter<Wander>();
        return;
    }

    if (enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        ++cycles_used;
        if (enemy.weapon().arrows_fired() > 6)
            enemy.weapon().reload_two();
    }
    follow_target(enemy);
}

void Recover::execute(Enemy &enemy, const float delta) const {
    const float reach =
        (enemy.route.route().size() > 1 ? waypoint_reach_cells : shelter_reach_cells) * Grid::cell_size;
    if (const auto point = steering_point(enemy, reach, delta))
        accelerate_toward(enemy, *point, enemy.simulation().enemy_tuning().recover_force, delta);
}

void Recover::decide(Enemy &enemy) {
    if (enemy.weapon().reloaded()) {
        enemy.fear = kinetra::uniform_between(enemy.simulation().behavior_random(), Enemy::spawn_fear_min,
                                              Enemy::reloaded_fear_max);
        enemy.route.stop();
        enemy.enter<Pursue>();
        return;
    }

    if (!enemy.line_of_sight && enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        enemy.weapon().reload_two();
    }

    const bool seen_without_route = enemy.line_of_sight && !enemy.route.following();
    const bool player_close = std::abs(enemy.body.position.x - enemy.target.x) <= Grid::cell_size * 2.5f &&
                              std::abs(enemy.body.position.y - enemy.target.y) <= Grid::cell_size * 2.5f;
    if (!seen_without_route && !player_close)
        return;
    const auto enemy_cell = Grid::cell_of(enemy.body.position);
    if (enemy_cell.row < 0)
        return;
    const auto &grid = enemy.simulation().grid();
    const auto player_cell = Grid::cell_of(enemy.target);
    const ShelterSearch search{enemy_cell.row * Grid::columns + enemy_cell.column,
                               player_cell.row * Grid::columns + player_cell.column, enemy.fear,
                               grid.revision(), enemy.generation()};
    if (memory.failed_shelter != search) {
        if (auto shelter = plan_shelter(grid, enemy.body.position, enemy.target, enemy.fear);
            !shelter.empty()) {
            enemy.route.follow(enemy.smoothed(std::move(shelter)));
            memory.failed_shelter.reset();
            return;
        }
        memory.failed_shelter = search;
    }
    if (enemy.hits_remaining == 1)
        enemy.enter<Kamikaze>();
}

void Hunt::execute(Enemy &enemy, const float delta) const {
    const float force = enemy.simulation().enemy_tuning().hunt_force;
    if (const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells, delta))
        accelerate_toward(enemy, *point, force, delta);
    else if (enemy.line_of_sight)
        accelerate_toward(enemy, enemy.target, force, delta);
}

void Hunt::decide(Enemy &enemy) {
    auto &weapon = enemy.weapon();
    if (weapon.cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        if (enemy.line_of_sight && !weapon.empty())
            shoot(enemy);
        else if (!weapon.reloaded())
            weapon.reload_two();
    }
    if (enemy.line_of_sight) {
        enemy.route.stop();
        return;
    }
    follow_target(enemy);
    if (!enemy.route.following()) {
        enemy.pursuit_goal.reset();
        follow_target(enemy);
    }
    enemy.frozen = !enemy.route.following();
}

void Kamikaze::execute(Enemy &enemy, const float delta) const {
    const float force = enemy.simulation().enemy_tuning().kamikaze_force;
    if (enemy.line_of_sight) {
        accelerate_toward(enemy, enemy.target, force, delta);
        enemy.route.stop();
        return;
    }
    if (const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells, delta))
        accelerate_toward(enemy, *point, force, delta);
}

void Kamikaze::decide(Enemy &enemy) {
    if (enemy.line_of_sight && !enemy.weapon().empty() && enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        shoot(enemy);
    } else if (!enemy.line_of_sight && enemy.weapon().arrows_fired() > 5 &&
               enemy.weapon().cooldown() <= 0.0f) {
        enemy.weapon().reload_two();
    }
    if (!enemy.line_of_sight)
        follow_target(enemy);
}
}
