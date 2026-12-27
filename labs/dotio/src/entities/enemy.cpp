#include "dotio/entities/enemy.h"
#include "dotio/ai/state.h"
#include "dotio/ai/wander.h"
#include "dotio/entities/neighbors.h"
#include "dotio/moments.h"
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
    : PhysicsObject(60.0f, radius, 0.2f, 0.2f, start, start_direction, true), simulation_(world),
      target(first_target), fear(start_fear) {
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

    if (hunter())
        strike_player();
    else
        player_bumped_into_enemy();
    if (!is_active || frozen)
        return;
    line_of_sight = is_in_line_of_sight();
    states_.visit([&](auto &state) { state.decide(*this); });
}

void Enemy::player_bumped_into_enemy() {
    if (!simulation_->round_over() &&
        sqrt(pow(body.position.x - simulation_->get_player().body.position.x, 2) +
             pow(body.position.y - simulation_->get_player().body.position.y, 2)) <
            (body.radius + simulation_->get_player().body.radius)) {
        if (is<Kamikaze>()) {
            if (!invulnerable)
                simulation_->get_player().health -= touch_damage;
            if (invulnerable && simulation_->get_player().health <= 0.0f)
                simulation_->get_player().health = 0.1f;
            else if (simulation_->get_player().health <= 0.0f)
                simulation_->end_round(DeathCause::kamikaze,
                                       body.position - simulation_->get_player().body.position);
            else if (!invulnerable) {
                auto hit = moment_of(MomentKind::player_hit, *this, simulation_->get_enemies());
                hit.at = simulation_->get_player().body.position;
                simulation_->add_moment(hit);
            }
        } else {
            if (simulation_->get_player().mana < simulation_->get_player().max_mana)
                simulation_->get_player().mana += is<Recover>() ? 40.0f : 20.0f;
            if (is<Recover>() && simulation_->get_player().health < simulation_->get_player().max_health)
                simulation_->get_player().health += 40.0f;
            simulation_->add_moment(moment_of(MomentKind::touch, *this, simulation_->get_enemies()));
        }
        is_active = false;
    }

    if (!is_active) {
        frozen = true;
        route.stop();
        body.velocity = {};
    }
}

void Enemy::strike_player() {
    auto &wait = states_.get_if<Hunt>()->touch_wait;
    wait = std::max(wait - 1, 0);
    auto &player = simulation_->get_player();
    if (wait > 0 || invulnerable || simulation_->round_over() ||
        kinetra::length(player.body.position - body.position) >= body.radius + player.body.radius)
        return;
    wait = decisions_per_touch;
    player.health -= hunter_touch_damage;
    if (player.health <= 0) {
        simulation_->end_round(DeathCause::hunter, body.position - player.body.position);
        return;
    }
    auto hit = moment_of(MomentKind::player_hit, *this, simulation_->get_enemies());
    hit.at = player.body.position;
    ++hit.hunters_left;
    simulation_->add_moment(hit);
}

void Enemy::separate_from_neighbors(const float delta) {
    const kinetra::Vec2 start = body.position;
    kinetra::integrate(body, delta, friction_);
    const kinetra::Vec2 unpushed = body.position;
    const kinetra::Vec2 moving = body.velocity;
    const auto searched = kinetra::bounds(body);
    searched_ = searched;

    auto &neighbors = simulation_->neighbors();
    auto &enemies = simulation_->get_enemies();
    for (const auto slot : neighbors.query(searched)) {
        dotio::Enemy &other = enemies[slot];
        if (!other.is_active || other.frozen || &other == this || hunter() || other.hunter())
            continue;

        if (const auto contact = kinetra::collide(body, other.body)) {
            kinetra::resolve_contact(body, other.body, *contact);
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

void Enemy::set_elite(bool elite) {
    elite_ = elite;
    body.radius = elite ? elite_radius : radius;
}

void Enemy::restore_hits() {
    full_hits_ = simulation_->difficulty_settings().enemy_hits * (is<Hunt>() ? hunter_hits
                                                                  : elite_   ? elite_hits
                                                                             : 1);
    hits_remaining = full_hits_;
}

kinetra::Vec2 Enemy::heading() const {
    if (!frozen && steering_ != kinetra::Vec2{})
        return kinetra::normalized(steering_);
    const auto way = route.following() ? route.route().front() : target;
    return kinetra::normalized(way - body.position);
}

void Enemy::initialize() {
    restore_hits();
    randomize_wander(*this);
}

std::vector<kinetra::Vec2> Enemy::smoothed(std::vector<kinetra::Vec2> planned) {
    return smoothed(body.position, std::move(planned));
}

std::vector<kinetra::Vec2> Enemy::smoothed(kinetra::Vec2 from, std::vector<kinetra::Vec2> planned) {
    auto &world = simulation();
    const auto &paths = world.enemy_tuning().paths;
    if (paths.smoothing == kinetra::PathSmoothing::none)
        return planned;
    const float push = world.enemy_tuning().pursue_force * world.difficulty_settings().movement_multiplier;
    const float turn = push > 0 ? kinetra::turn_radius(settling_speed(push), push) : 0;
    const float fillet = turn > 0 ? turn : 0.5f * Grid::cell_size;
    auto result = smooth_route(world.grid(), from, std::move(planned), paths, body.radius, fillet);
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
    const float interval = max_cooldown_ * simulation_->difficulty_settings().fire_interval_multiplier;
    weapon_.start_cooldown(is<Hunt>() ? hunter_fire_interval * interval : interval);
}
void Enemy::stand_up() {
    ++generation_;
    steering_ = separation_ = wanted_ = {};
    searched_.reset();
    contacts_.clear();
    steered_passing_ = false;
    restore_hits();
    is_active = true;
    reset_cooldown();
    weapon_.refill();
    route.stop();
    pursuit_goal.reset();
    route_via.reset();
}

void Enemy::reset() {
    enter<Wander>();
    stand_up();
    fear = kinetra::uniform_between(simulation_->behavior_random(), spawn_fear_min, spawn_fear_max);
    randomize_wander(*this);
}

void Enemy::hunt(const kinetra::Vec2 from) {
    enter<Hunt>();
    elite_ = false;
    body.radius = hunter_radius;
    body.position = from;
    body.velocity = {};
    target = simulation_->get_player().body.position;
    fear = 0;
    frozen = false;
    stand_up();
}
}
