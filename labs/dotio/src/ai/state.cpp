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
/// Distance at which an enemy passes a waypoint, in grid cells: it turns toward the next one
/// before it reaches the cell center, so it keeps moving.
constexpr float waypoint_reach_cells = 0.666f;
/// Distance at which a recovering enemy passes the last waypoint of its shelter route, in
/// grid cells: it hides at the shelter's center.
constexpr float shelter_reach_cells = 0.1f;

/// The point `enemy` steers toward on its route, or nothing for an empty route. A waypoint
/// closer than `reach` legacy pixels is passed and the next one taken; after the last one
/// is passed, the enemy still steers toward it for this update.
std::optional<kinetra::Vec2> steering_point(Enemy &enemy, float reach) {
    auto &route = enemy.path;
    if (route.empty())
        return std::nullopt;
    auto point = route.next();
    if (kinetra::length(point - enemy.position) < reach) {
        route.advance();
        if (!route.empty())
            point = route.next();
    }
    return point;
}

/// Accelerates `enemy` toward `point` by `force` legacy pixels per update, over `delta`
/// updates and scaled by the difficulty's movement multiplier, as every state does.
void accelerate_toward(Enemy &enemy, kinetra::Vec2 point, float force, float delta) {
    if (point == enemy.position)
        return;
    const kinetra::Vec2 acceleration = kinetra::normalized(point - enemy.position) * force;
    enemy.apply_force(acceleration * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

/// Velocity of an arrow that `enemy` fires at its target: `arrow_speed` long, aimed at the
/// target and led by `prediction` times the lead angle of the target's motion.
kinetra::Vec2 aimed_arrow(const Enemy &enemy, float arrow_speed, float prediction) {
    const kinetra::Vec2 heading{arrow_speed, 0.0f};
    const float lead =
        kinetra::lead_angle(kinetra::length(enemy.target_velocity), arrow_speed,
                            kinetra::signed_angle(enemy.target_velocity, enemy.position - enemy.target));
    return kinetra::rotated(heading, kinetra::signed_angle(heading, enemy.target - enemy.position) +
                                         prediction * lead);
}

/// Plans a new route to the enemy's target when it has none or its route ends in another
/// cell than the target's: the target moved since the route was planned. A failed plan keeps
/// the old route, as the original game did.
void follow_target(Enemy &enemy) {
    if (!enemy.path.empty() && Grid::cell_of(enemy.path.destination()) == Grid::cell_of(enemy.target))
        return;
    if (auto route = plan_route(enemy.simulation().grid(), enemy.position, enemy.target); !route.empty())
        enemy.path = std::move(route);
}
void execute_wander(Enemy &enemy, const float delta) {
    if (enemy.simulation().enemy_tuning().wander == WanderMode::steering) {
        steer_wander(enemy, delta);
        return;
    }
    const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells);
    if (!point)
        return;
    // The original game aims at a random point around the waypoint, wider than tall, every
    // update, so path wanderers sway along their route.
    const float angle =
        kinetra::uniform_unit(enemy.simulation().behavior_random()) * 2 * std::numbers::pi_v<float>;
    const kinetra::Vec2 displacement{Grid::cell_size * kinetra::cos(angle),
                                     Grid::cell_size * 0.4f * kinetra::sin(angle)};
    const kinetra::Vec2 force = kinetra::normalized(*point + displacement - enemy.position) *
                                enemy.simulation().enemy_tuning().wander_force;
    enemy.apply_force(force * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

void decide_wander(Enemy &enemy) {
    if (enemy.line_of_sight) {
        enemy.path.clear();
        enemy.set_state(EnemyState::attack);
        return;
    }

    if (enemy.simulation().enemy_tuning().wander == WanderMode::steering) {
        drift_wander_heading(enemy);
        return;
    }

    if (enemy.path.empty()) {
        if (const auto cell = Grid::cell_of(enemy.position); cell.row >= 0) {
            auto &world = enemy.simulation();
            const auto goal = world.grid().generate_grid_entry(cell, world.behavior_random());
            enemy.path = plan_route(world.grid(), enemy.position, Grid::center_of(goal));
        }
    }
}

void execute_attack(Enemy &enemy, const float delta) {
    bool boundary =
        sqrt(pow(enemy.position.x - enemy.target.x, 2) + pow(enemy.position.y - enemy.target.y, 2)) <
        (dotio::Grid::cell_size * (enemy.fear * (enemy.weapon().used_ratio())) +
         dotio::Grid::cell_size * 0.5f);

    kinetra::Vec2 force = {
        kinetra::normalized(boundary ? enemy.position - enemy.target : enemy.target - enemy.position) *
        enemy.simulation().enemy_tuning().attack_force};

    enemy.apply_force(force * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

void decide_attack(Enemy &enemy) {
    // Kamikaze is a last-health behavior; fuzzy combat rules still choose when to commit.
    if (enemy.hits_remaining == 1 &&
        dotio::Fuzzy::evaluate(enemy.distance(), enemy.fear,
                               static_cast<float>(enemy.weapon().arrows_fired()))) {
        enemy.set_state(EnemyState::kamikaze);
        return;
    }
    if (enemy.weapon().empty()) {
        enemy.set_state(EnemyState::recover);
        return;
    }
    if (!enemy.line_of_sight) {
        enemy.reset_pursuit();
        enemy.set_state(EnemyState::pursue);
        return;
    }

    if (enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        enemy.weapon().fire();
        const auto &settings = enemy.simulation().difficulty_settings();
        enemy.simulation().add_arrow(enemy.position,
                                     aimed_arrow(enemy, settings.projectile_speed, settings.prediction));
    }
}

void execute_pursue(Enemy &enemy, const float delta) {
    if (const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells))
        accelerate_toward(enemy, *point, enemy.simulation().enemy_tuning().pursue_force, delta);
}

void decide_pursue(Enemy &enemy) {
    if (enemy.line_of_sight) {
        enemy.path.clear();
        enemy.set_state(EnemyState::attack);
        return;
    }
    if (enemy.pursuit_exhausted()) {
        enemy.path.clear();
        enemy.set_state(EnemyState::wander);
        return;
    }

    if (enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        enemy.count_pursuit_cycle();
        if (enemy.weapon().arrows_fired() > 6)
            enemy.weapon().reload_two();
    }
    follow_target(enemy);
}

void execute_recover(Enemy &enemy, const float delta) {
    // The last waypoint is the shelter itself: the enemy goes all the way to its center.
    const float reach =
        (enemy.path.size() > 1 ? waypoint_reach_cells : shelter_reach_cells) * Grid::cell_size;
    if (const auto point = steering_point(enemy, reach))
        accelerate_toward(enemy, *point, enemy.simulation().enemy_tuning().recover_force, delta);
}

void decide_recover(Enemy &enemy) {
    if (enemy.weapon().reloaded()) {
        enemy.fear = kinetra::uniform_between(enemy.simulation().behavior_random(), Enemy::spawn_fear_min,
                                              Enemy::reloaded_fear_max);
        enemy.path.clear();
        enemy.reset_pursuit();
        enemy.set_state(EnemyState::pursue);
        return;
    }

    if (!enemy.line_of_sight && enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        enemy.weapon().reload_two();
    }

    // Seen without a shelter to go to, or caught near the player: look for a (new) shelter.
    const bool seen_without_route = enemy.line_of_sight && enemy.path.empty();
    const bool player_close = std::abs(enemy.position.x - enemy.target.x) <= Grid::cell_size * 2.5f &&
                              std::abs(enemy.position.y - enemy.target.y) <= Grid::cell_size * 2.5f;
    if (!seen_without_route && !player_close)
        return;
    const auto enemy_cell = Grid::cell_of(enemy.position);
    if (enemy_cell.row < 0)
        return;
    const auto &grid = enemy.simulation().grid();
    const auto player_cell = Grid::cell_of(enemy.target);
    const ShelterSearch search{enemy_cell.row * Grid::columns + enemy_cell.column,
                               player_cell.row * Grid::columns + player_cell.column, enemy.fear,
                               grid.revision(), enemy.generation()};
    // A search that found nothing is repeated only when one of its cells, the fear, the walls
    // or the spawn changed. Sight is tested from the player's exact position, so a step within
    // its cell could hide a cell that was in sight; that shelter waits for the next cell change.
    if (enemy.failed_shelter != search) {
        if (auto shelter = plan_shelter(grid, enemy.position, enemy.target, enemy.fear); !shelter.empty()) {
            enemy.path = std::move(shelter);
            enemy.failed_shelter.reset();
            return;
        }
        enemy.failed_shelter = search;
    }
    if (enemy.hits_remaining == 1)
        enemy.set_state(EnemyState::kamikaze);
}

void execute_kamikaze(Enemy &enemy, const float delta) {
    const float force = enemy.simulation().enemy_tuning().kamikaze_force;
    if (enemy.line_of_sight) {
        accelerate_toward(enemy, enemy.target, force, delta);
        enemy.path.clear();
        return;
    }
    if (const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells))
        accelerate_toward(enemy, *point, force, delta);
}

void decide_kamikaze(Enemy &enemy) {
    if (enemy.line_of_sight && !enemy.weapon().empty() && enemy.weapon().cooldown() <= 0.0f) {
        enemy.reset_cooldown();
        enemy.weapon().fire();
        const auto &settings = enemy.simulation().difficulty_settings();
        enemy.simulation().add_arrow(enemy.position,
                                     aimed_arrow(enemy, settings.projectile_speed, settings.prediction));
    } else if (!enemy.line_of_sight && enemy.weapon().arrows_fired() > 5 &&
               enemy.weapon().cooldown() <= 0.0f) {
        enemy.weapon().reload_two();
    }
    if (!enemy.line_of_sight)
        follow_target(enemy);
}
} // namespace

void execute(EnemyState state, Enemy &enemy, float delta) {
    switch (state) {
    case EnemyState::wander:
        return execute_wander(enemy, delta);
    case EnemyState::attack:
        return execute_attack(enemy, delta);
    case EnemyState::pursue:
        return execute_pursue(enemy, delta);
    case EnemyState::recover:
        return execute_recover(enemy, delta);
    case EnemyState::kamikaze:
        return execute_kamikaze(enemy, delta);
    }
}

void decide(EnemyState state, Enemy &enemy) {
    switch (state) {
    case EnemyState::wander:
        return decide_wander(enemy);
    case EnemyState::attack:
        return decide_attack(enemy);
    case EnemyState::pursue:
        return decide_pursue(enemy);
    case EnemyState::recover:
        return decide_recover(enemy);
    case EnemyState::kamikaze:
        return decide_kamikaze(enemy);
    }
}
} // namespace dotio
