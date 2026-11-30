#include "dotio/entities/enemy.h"
#include "dotio/ai/state.h"
#include "dotio/ai/wander.h"
#include "dotio/entities/physics_adapter.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dotio {
Enemy::Enemy() : PhysicsObject() {
}

Enemy::Enemy(Simulation *world, kinetra::Vec2 start, kinetra::Vec2 first_target, const float start_direction,
             const float start_fear)
    : PhysicsObject(60.0f, dotio::Grid::cell_size * 0.2, 0.2f, 0.2f, start, start_direction, true),
      simulation_(world), target(first_target), path{}, fear(start_fear) {
}

void Enemy::update(const float delta) {
    steering_ = separation_ = wanted_ = {};
    sensed_cells_.clear();
    contacts_.clear();
    steered_passing_ = false;
    if (frozen || target == position)
        return;

    const auto initial_velocity = velocity;
    steered_passing_ = passing_target.has_value();
    if (passing_target)
        steer_passing(delta);
    else
        execute(state_, *this, delta);
    steering_ = velocity - initial_velocity;
    // A state pushes toward where it wants to go; at its force the enemy settles at one speed.
    if (aided && !steered_passing_)
        wanted_ = kinetra::normalized(steering_) * settling_speed(steering_limit());
    separate_from_neighbors(delta);
}

float Enemy::state_force() {
    return simulation_->enemy_tuning().*traits(state_).force;
}

float Enemy::steering_limit() {
    return state_force() * simulation_->difficulty_settings().movement_multiplier;
}

void Enemy::steer_passing(const float delta) {
    const auto &tuning = simulation_->enemy_tuning();
    const float force = (state_ == EnemyState::recover  ? tuning.recover_force
                         : state_ == EnemyState::pursue ? tuning.pursue_force
                                                        : tuning.wander_force) *
                        simulation_->difficulty_settings().movement_multiplier * delta;
    const kinetra::Vec2 offset = *passing_target - position;
    // Friction takes a fifth of the speed every update, so a constant push settles at four
    // times its size. Within that reach the wanted speed shrinks with the distance, a fifth
    // of it per update, so the enemy comes to rest at the target instead of circling it.
    const float wanted = std::min(4 * force, kinetra::length(offset) / 5);
    if (aided)
        wanted_ = kinetra::normalized(offset) * wanted;
    const kinetra::Vec2 change = kinetra::normalized(offset) * wanted - velocity;
    apply_force(kinetra::length(change) > force ? kinetra::normalized(change) * force : change,
                0.5f * get_mass());
}

void Enemy::tick() {
    if (frozen || target == position)
        return;

    weapon_.count_down(simulation_->get_tick_rate());

    player_bumped_into_enemy();
    if (!is_active || frozen)
        return;
    line_of_sight = is_in_line_of_sight();
    decide(state_, *this);
}

void Enemy::draw(dotio::Renderer &renderer) {
    // Unless invulnerable, every enemy is red but a kamikaze, which keeps its own color.
    renderer.draw_circle(position, radius,
                         state_ == EnemyState::kamikaze || invulnerable ? traits(state_).color
                                                                        : state_color::attack);
}

void Enemy::player_bumped_into_enemy() {
    if (sqrt(pow(position.x - simulation_->get_player().position.x, 2) +
             pow(position.y - simulation_->get_player().position.y, 2)) < (radius * 2)) {
        if (state_ == EnemyState::kamikaze) {
            if (!invulnerable)
                simulation_->get_player().health -= 30.0f;
            if (invulnerable && simulation_->get_player().health <= 0.0f)
                simulation_->get_player().health = 0.1f;
            else if (simulation_->get_player().health <= 0.0f)
                simulation_->reset();
        } else {
            if (simulation_->get_player().mana < simulation_->get_player().max_mana)
                simulation_->get_player().mana += state_ == EnemyState::recover ? 40.0f : 20.0f;
            if (state_ == EnemyState::recover &&
                simulation_->get_player().health < simulation_->get_player().max_health)
                simulation_->get_player().health += 40.0f;
        }
        is_active = false;
    }

    if (!is_active) {
        // All replacements go through timed offscreen spawning, including contact kills.
        frozen = true;
        path.clear();
        velocity = {};
    }
}

void Enemy::separate_from_neighbors(const float delta) {
    auto motion = dotio::physics_body(*this);
    kinetra::integrate(motion, delta, friction_);
    velocity = motion.velocity;

    kinetra::Vec2 next{position + velocity};
    uint8_t mask =
        dotio::math::GridEntry::neighbor_mask(next, radius, dotio::Grid::origin, dotio::Grid::cell_size);
    dotio::math::GridEntry cells[4]{{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};

    dotio::math::GridEntry::neighbor_cells(mask, next, dotio::Grid::origin, dotio::Grid::cell_size,
                                           dotio::Grid::grid_size, cells);

    bool keep[4]{false, false, false, false};
    if (aided)
        for (const auto &cell : cells)
            if (cell.row >= 0 && cell.column >= 0)
                sensed_cells_.push_back(cell);

    // Where the enemy would be without its neighbors, to record what they push it by.
    const kinetra::Vec2 unpushed = next;
    for (int i = 0; i < 4; i++) {
        dotio::math::GridEntry *np = &cells[i];

        if (simulation_->neighbor_index.contains(*np))
            for (auto o : simulation_->neighbor_index[*np]) {
                dotio::Enemy &other = *(dotio::Enemy *)o;
                if (!other.is_active || other.frozen)
                    continue;

                if (&other == this)
                    continue;

                auto body = dotio::physics_body(*this);
                body.position = next;
                auto neighbor = dotio::physics_body(other);
                if (const auto contact = kinetra::collide(body, neighbor)) {
                    kinetra::resolve_contact(body, neighbor, *contact);
                    next = body.position;
                    dotio::apply_body(other, neighbor);
                    if (aided)
                        contacts_.push_back({other.position, other.radius});
                }
            }
    }

    separation_ = next - unpushed;
    velocity = next - position;

    motion = dotio::physics_body(*this);
    kinetra::integrate(motion, delta);
    dotio::apply_body(*this, motion);

    mask =
        dotio::math::GridEntry::neighbor_mask(position, radius, dotio::Grid::origin, dotio::Grid::cell_size);
    cells[0] = {-1, -1};
    cells[1] = {-1, -1};
    cells[2] = {-1, -1};
    cells[3] = {-1, -1};

    dotio::math::GridEntry::neighbor_cells(mask, position, dotio::Grid::origin, dotio::Grid::cell_size,
                                           dotio::Grid::grid_size, cells);

    keep[0] = false;
    keep[1] = false;
    keep[2] = false;
    keep[3] = false;

    for (int i = 0; i < 4; i++) {
        dotio::math::GridEntry *np = &cells[i];

        if (np->row == -1)
            continue;

        if (simulation_->neighbor_index[*np].contains(this))
            keep[i] = true;
    }

    for (int i = 0; i < 4; i++) {
        dotio::math::GridEntry *np = &cells[i];
        dotio::math::GridEntry *lp = &registered_cells[i];

        if (np->row != lp->row || np->column != lp->column) {
            if (np->row == -1 || np->column == -1) {
                if (simulation_->neighbor_index.contains(*lp))
                    simulation_->neighbor_index[*lp].erase(this);

                if (simulation_->neighbor_index[*lp].empty())
                    simulation_->neighbor_index.erase(*lp);

                *lp = *np;
                continue;
            }

            if (!keep[i]) {
                if (simulation_->neighbor_index.contains(*lp))
                    simulation_->neighbor_index[*lp].erase(this);

                simulation_->neighbor_index[*np].insert(this);

                if (simulation_->neighbor_index[*lp].empty())
                    simulation_->neighbor_index.erase(*lp);
            }

            *lp = *np;
        }
    }
}

void Enemy::initialize() {
    hits_remaining = simulation_->difficulty_settings().enemy_hits;
    randomize_wander(*this);
}

Simulation &Enemy::simulation() {
    return *simulation_;
}

bool Enemy::is_in_line_of_sight() {
    if (kinetra::Vec2 _;
        simulation_->grid().is_intersecting_any_cell({position, simulation_->get_player().position}, _))
        return false;
    else {
        return true;
    }
}
bool Enemy::pursuit_exhausted() const {
    return pursuit_cycles_used_ >= simulation_->difficulty_settings().pursuit_cycles;
}
float Enemy::distance() const {
    return std::max(std::abs(position.x - target.x), std::abs(position.y - target.y));
}

void Enemy::count_pursuit_cycle() {
    pursuit_cycles_used_ += 1;
}
void Enemy::reset_cooldown() {
    weapon_.start_cooldown(max_cooldown_ * simulation_->difficulty_settings().fire_interval_multiplier);
}
void Enemy::reset_pursuit() {
    pursuit_cycles_used_ = 0;
}
void Enemy::reset() {
    ++generation_;
    steering_ = separation_ = {};
    steered_passing_ = false;
    hits_remaining = simulation_->difficulty_settings().enemy_hits;
    fear = kinetra::uniform_between(simulation_->behavior_random(), spawn_fear_min, spawn_fear_max);
    state_ = EnemyState::wander;
    randomize_wander(*this);
    is_active = true;
    reset_cooldown();
    weapon_.refill();
    pursuit_cycles_used_ = 0;
    path.clear();
}
} // namespace dotio
