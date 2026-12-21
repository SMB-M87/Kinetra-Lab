#include "dotio/entities/player.h"
#include "dotio/simulation.h"
#include <cmath>

namespace dotio {
Player::Player() : PhysicsObject() {
}

Player::Player(Simulation *world, kinetra::Vec2 start, const float start_direction)
    : PhysicsObject(80.0f, dotio::Grid::cell_size * 0.2, 0.2f, 0.2f, start, start_direction, true),
      simulation_(world) {
}

void Player::update(const float delta) {
    mana += 0.10f * delta;
    if (mana > max_mana)
        mana = max_mana;

    health += 0.01f * delta;
    if (health > max_health)
        health = max_health;

    cooldown -= 1.0f * delta;
    if (cooldown <= 0.0f)
        cooldown = 0.0f;

    kinetra::Vec2 normal_heading = heading;

    normal_heading.x = heading.x * sqrtf(1.0f - 0.5f * (heading.y * heading.y));
    normal_heading.y = heading.y * sqrtf(1.0f - 0.5f * (heading.x * heading.x));

    apply_force(normal_heading * speed * delta, 0.5f * get_mass());
    PhysicsObject::update(delta);
}

void Player::shoot(const kinetra::Vec2 mouse, const bool invulnerable) {
    if (mana < 10.0f || cooldown > 0.0f)
        return;

    kinetra::Vec2 force{shot_speed(), 0.0f};
    const auto aim = mouse - body.position;
    force = kinetra::rotated(force, kinetra::atan2(aim.y, aim.x));
    simulation_->add_bolt(body.position, force);
    if (!invulnerable)
        mana -= 10.0f;
    cooldown = max_cooldown;
}

float Player::shot_speed() const {
    return 6.0f + (bolt_speed * (static_cast<float>(kills) / max_bullet_kills));
}
}
