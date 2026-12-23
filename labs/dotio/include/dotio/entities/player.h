#pragma once

#include <kinetra/simulation/state_text.h>

#include "dotio/entities/physics_object.h"
#include "dotio/navigation/grid.h"

namespace dotio {
class Simulation;

class Player final : public PhysicsObject {
  private:
    Simulation *simulation_{};

  public:
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);
    float speed{1.0f};
    float health{100.0f};
    float max_health{100.0f};
    float mana{100.0f};
    float max_mana{100.0f};
    float cooldown{20.0f};
    float max_cooldown{20.0f};
    float bolt_speed{10.0f};
    int kills{1};
    float max_bullet_kills{100.0f};
    kinetra::Vec2 heading;

    Player();

    explicit Player(Simulation *world, kinetra::Vec2 position, float direction);

    void join(Simulation &world) { simulation_ = &world; }
    void update(float delta);

    void shoot(const kinetra::Vec2 mouse, const bool invulnerable);
    float shot_speed() const;
};
}
