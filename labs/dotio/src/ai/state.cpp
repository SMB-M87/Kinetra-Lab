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
/// Look-ahead of pure pursuit along a route, in grid cells, when EnemyTuning::paths asks for
/// it (#247).
constexpr float pursuit_lookahead_cells = 1;

/// The point `enemy` steers toward on its route `delta` updates after the last one, or
/// nothing while it follows no trip. A waypoint closer than `reach` legacy pixels is passed
/// and the next one taken (PassWithin); after the last one is passed, the trip ends and the
/// enemy still steers toward that waypoint for this update. An enemy at a nonfinite position
/// steers nowhere, so it cannot stop the game.
std::optional<kinetra::Vec2> steering_point(Enemy &enemy, float reach, float delta) {
    auto &route = enemy.route;
    if (!route.following() || !kinetra::finite(enemy.body.position))
        return std::nullopt;
    const bool pursuit = enemy.simulation().enemy_tuning().paths.pursuit;
    const auto point = route.advance(enemy.body.position, delta,
                                     FollowRoute{reach, pursuit, pursuit_lookahead_cells * Grid::cell_size});
    if (route.route().empty())
        route.stop();
    return point;
}

/// Accelerates `enemy` toward `point` by `force` legacy pixels per update, over `delta`
/// updates and scaled by the difficulty's movement multiplier, as every state does.
void accelerate_toward(Enemy &enemy, kinetra::Vec2 point, float force, float delta) {
    if (point == enemy.body.position)
        return;
    const kinetra::Vec2 acceleration = kinetra::normalized(point - enemy.body.position) * force;
    enemy.apply_force(acceleration * (delta * enemy.simulation().difficulty_settings().movement_multiplier),
                      0.5f * enemy.get_mass());
}

/// Velocity of an arrow that `enemy` fires at its target: `arrow_speed` long, aimed at the
/// target and led by `prediction` times the lead angle of the target's motion.
kinetra::Vec2 aimed_arrow(const Enemy &enemy, float arrow_speed, float prediction) {
    const kinetra::Vec2 heading{arrow_speed, 0.0f};
    const float lead =
        kinetra::lead_angle(kinetra::length(enemy.target_velocity), arrow_speed,
                            kinetra::signed_angle(enemy.target_velocity, enemy.body.position - enemy.target));
    return kinetra::rotated(heading, kinetra::signed_angle(heading, enemy.target - enemy.body.position) +
                                         prediction * lead);
}

/// Plans a new route when the enemy follows none, its route ends in another cell than the
/// player's (the player moved since the route was planned), or, in the pursuit group (#248), it
/// leads through another cell than Enemy::pursuit_goal's: the route to the player, or in the
/// group a route to the goal that goes on to the player, so the enemy keeps its pace through the
/// goal instead of stopping there. An enemy that leaves the group keeps its route while it still
/// ends at the player. A failed plan keeps the old route, as the original game did.
void follow_target(Enemy &enemy) {
    const auto via = enemy.pursuit_goal ? std::optional(Grid::cell_of(*enemy.pursuit_goal)) : std::nullopt;
    if (enemy.route.following() && Grid::cell_of(*enemy.route.goal()) == Grid::cell_of(enemy.target) &&
        (!via || enemy.route_via == via))
        return;
    const auto &grid = enemy.simulation().grid();
    auto route = plan_route(grid, enemy.body.position, enemy.pursuit_goal.value_or(enemy.target));
    if (route.empty())
        return;
    if (via) {
        // plan_route() gives the waypoints after its start, so the goal is not repeated.
        const auto rest = plan_route(grid, *enemy.pursuit_goal, enemy.target);
        if (rest.empty())
            return;
        route.insert(route.end(), rest.begin(), rest.end());
    }
    enemy.route_via = via;
    enemy.route.follow(enemy.smoothed(std::move(route)));
}
} // namespace

void Wander::execute(Enemy &enemy, const float delta) const {
    if (enemy.simulation().enemy_tuning().wander == WanderMode::steering) {
        steer_wander(enemy, delta);
        return;
    }
    const auto point = steering_point(enemy, Grid::cell_size * waypoint_reach_cells, delta);
    if (!point)
        return;
    // The original game aims at a random point around the waypoint, wider than tall, every
    // update, so path wanderers sway along their route.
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
    // Kamikaze is a last-health behavior; fuzzy combat rules still choose when to commit.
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
        enemy.weapon().fire();
        const auto &settings = enemy.simulation().difficulty_settings();
        enemy.simulation().add_arrow(enemy.body.position,
                                     aimed_arrow(enemy, settings.projectile_speed, settings.prediction));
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
    // The last waypoint is the shelter itself: the enemy goes all the way to its center.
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

    // Seen without a shelter to go to, or caught near the player: look for a (new) shelter.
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
    // A search that found nothing is repeated only when one of its cells, the fear, the walls
    // or the spawn changed. Sight is tested from the player's exact position, so a step within
    // its cell could hide a cell that was in sight; that shelter waits for the next cell change.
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
        enemy.weapon().fire();
        const auto &settings = enemy.simulation().difficulty_settings();
        enemy.simulation().add_arrow(enemy.body.position,
                                     aimed_arrow(enemy, settings.projectile_speed, settings.prediction));
    } else if (!enemy.line_of_sight && enemy.weapon().arrows_fired() > 5 &&
               enemy.weapon().cooldown() <= 0.0f) {
        enemy.weapon().reload_two();
    }
    if (!enemy.line_of_sight)
        follow_target(enemy);
}
} // namespace dotio
