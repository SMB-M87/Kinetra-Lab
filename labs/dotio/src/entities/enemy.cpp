#include "dotio/entities/enemy.h"
#include "dotio/ai/state.h"
#include "dotio/ai/wander.h"
#include "dotio/entities/neighbors.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace dotio {
Enemy::Enemy() : PhysicsObject() {
}

Enemy::Enemy(Simulation *world, kinetra::Vec2 start, kinetra::Vec2 first_target, const float start_direction,
             const float start_fear)
    : PhysicsObject(60.0f, dotio::Grid::cell_size * 0.2, 0.2f, 0.2f, start, start_direction, true),
      simulation_(world), target(first_target), fear(start_fear) {
}

void Enemy::update(const float delta) {
    steering_ = separation_ = wanted_ = {};
    searched_.reset();
    contacts_.clear();
    steered_passing_ = false;
    if (frozen || target == body.position)
        return;

    const auto initial_velocity = body.velocity;
    steered_passing_ = passing_target.has_value();
    if (passing_target)
        steer_passing(delta);
    else
        states_.visit([&](const auto &state) { state.execute(*this, delta); });
    steering_ = body.velocity - initial_velocity;
    // A state pushes toward where it wants to go; at its force the enemy settles at one speed.
    // The aids of every enemy are recorded, as cheap as they are, so a view can show them for
    // any enemy it chooses later, also while the world stands still.
    if (!steered_passing_)
        wanted_ = kinetra::normalized(steering_) * settling_speed(steering_limit());
    separate_from_neighbors(delta);
}

float Enemy::state_force() {
    return simulation_->enemy_tuning().*state_traits().force;
}

float Enemy::steering_limit() {
    return state_force() * simulation_->difficulty_settings().movement_multiplier;
}

void Enemy::steer_passing(const float delta) {
    const auto &tuning = simulation_->enemy_tuning();
    const float force = (is<Recover>()  ? tuning.recover_force
                         : is<Pursue>() ? tuning.pursue_force
                                        : tuning.wander_force) *
                        simulation_->difficulty_settings().movement_multiplier * delta;
    const kinetra::Vec2 offset = *passing_target - body.position;
    // Friction takes a fifth of the speed every update, so a constant push settles at four
    // times its size. Within that reach the wanted speed shrinks with the distance, a fifth
    // of it per update, so the enemy comes to rest at the target instead of circling it.
    const float wanted = std::min(4 * force, kinetra::length(offset) / 5);
    wanted_ = kinetra::normalized(offset) * wanted;
    const kinetra::Vec2 change = kinetra::normalized(offset) * wanted - body.velocity;
    apply_force(kinetra::length(change) > force ? kinetra::normalized(change) * force : change,
                0.5f * get_mass());
}

void Enemy::tick() {
    if (frozen || target == body.position)
        return;

    weapon_.count_down(simulation_->get_tick_rate());

    player_bumped_into_enemy();
    if (!is_active || frozen)
        return;
    line_of_sight = is_in_line_of_sight();
    // A decision may enter another state; the machine keeps the deciding one alive to its end.
    states_.visit([&](auto &state) { state.decide(*this); });
}

void Enemy::player_bumped_into_enemy() {
    // The dying ticks: a player whose round is over bumps into nothing.
    if (!simulation_->round_over() &&
        sqrt(pow(body.position.x - simulation_->get_player().body.position.x, 2) +
             pow(body.position.y - simulation_->get_player().body.position.y, 2)) < (body.radius * 2)) {
        if (is<Kamikaze>()) {
            if (!invulnerable)
                simulation_->get_player().health -= 30.0f;
            if (invulnerable && simulation_->get_player().health <= 0.0f)
                simulation_->get_player().health = 0.1f;
            else if (simulation_->get_player().health <= 0.0f)
                simulation_->end_round(DeathCause::kamikaze,
                                       body.position - simulation_->get_player().body.position);
        } else {
            if (simulation_->get_player().mana < simulation_->get_player().max_mana)
                simulation_->get_player().mana += is<Recover>() ? 40.0f : 20.0f;
            if (is<Recover>() && simulation_->get_player().health < simulation_->get_player().max_health)
                simulation_->get_player().health += 40.0f;
        }
        is_active = false;
    }

    if (!is_active) {
        // All replacements go through timed offscreen spawning, including contact kills.
        frozen = true;
        route.stop();
        body.velocity = {};
    }
}

void Enemy::separate_from_neighbors(const float delta) {
    // Friction, then the move of this update: the held body stands where it would end
    // without its neighbors.
    const kinetra::Vec2 start = body.position;
    kinetra::integrate(body, delta, friction_);
    const kinetra::Vec2 unpushed = body.position;
    const kinetra::Vec2 moving = body.velocity;
    const auto searched = kinetra::bounds(body);
    searched_ = searched;

    auto &neighbors = simulation_->neighbors();
    auto &enemies = simulation_->get_enemies();
    // Each push moves the enemy before it tests the next neighbor, in pool order.
    for (const auto slot : neighbors.query(searched)) {
        dotio::Enemy &other = enemies[slot];
        if (!other.is_active || other.frozen || &other == this)
            continue;

        if (const auto contact = kinetra::collide(body, other.body)) {
            kinetra::resolve_contact(body, other.body, *contact);
            // Every neighbor meets the enemy at the velocity of its own move; what the pushes
            // do to it is its displacement, which becomes its velocity below.
            body.velocity = moving;
            neighbors.moved(other);
            contacts_.push_back({other.body.position, other.body.radius});
        }
    }

    separation_ = body.position - unpushed;
    if (delta > 0)
        body.velocity = (body.position - start) / delta;
}

std::vector<dotio::math::GridEntry> Enemy::sensed_cells() const {
    std::vector<dotio::math::GridEntry> cells;
    if (!searched_)
        return cells;
    const auto first = kinetra::grid_cell(searched_->min, dotio::Grid::cell_size, dotio::Grid::origin);
    const auto last = kinetra::grid_cell(searched_->max, dotio::Grid::cell_size, dotio::Grid::origin);
    for (int row = first.row; row <= last.row; ++row)
        for (int column = first.column; column <= last.column; ++column)
            if (const dotio::math::GridEntry cell{row, column};
                dotio::math::GridEntry::in_bounds(cell, dotio::Grid::grid_size))
                cells.push_back(cell);
    return cells;
}

void Enemy::initialize() {
    hits_remaining = simulation_->difficulty_settings().enemy_hits;
    randomize_wander(*this);
}

std::vector<kinetra::Vec2> Enemy::smoothed(std::vector<kinetra::Vec2> planned) {
    auto &world = simulation();
    const auto &paths = world.enemy_tuning().paths;
    if (paths.smoothing == kinetra::PathSmoothing::none)
        return planned;
    const float push = world.enemy_tuning().pursue_force * world.difficulty_settings().movement_multiplier;
    const float fillet = push > 0 ? kinetra::turn_radius(settling_speed(push), push) : 0.5f * Grid::cell_size;
    auto result = smooth_route(world.grid(), body.position, std::move(planned), paths, body.radius, fillet);
    world.count_smoothing_fallbacks(result.fallbacks);
    return std::move(result.waypoints);
}

Simulation &Enemy::simulation() {
    return *simulation_;
}

bool Enemy::is_in_line_of_sight() {
    if (kinetra::Vec2 _; simulation_->grid().is_intersecting_any_cell(
            {body.position, simulation_->get_player().body.position}, _))
        return false;
    else {
        return true;
    }
}
float Enemy::distance() const {
    return std::max(std::abs(body.position.x - target.x), std::abs(body.position.y - target.y));
}

void Enemy::reset_cooldown() {
    weapon_.start_cooldown(max_cooldown_ * simulation_->difficulty_settings().fire_interval_multiplier);
}
void Enemy::reset() {
    ++generation_;
    steering_ = separation_ = wanted_ = {};
    searched_.reset();
    contacts_.clear();
    steered_passing_ = false;
    hits_remaining = simulation_->difficulty_settings().enemy_hits;
    fear = kinetra::uniform_between(simulation_->behavior_random(), spawn_fear_min, spawn_fear_max);
    enter<Wander>();
    randomize_wander(*this);
    is_active = true;
    reset_cooldown();
    weapon_.refill();
    route.stop();
    pursuit_goal.reset();
    route_via.reset();
}
} // namespace dotio
