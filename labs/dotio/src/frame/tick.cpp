#include "dotio/frame/tick.h"

#include "dotio/simulation.h"

#include <algorithm>

namespace dotio {
bool GameTick::run(Simulation &simulation, const TickInput &input, kinetra::Vec2 &aim) {
    auto &player = simulation.get_player();
    player.heading = input.heading;
    player.speed = 1;
    player.update(1);
    aim -= simulation.stream_around_player();
    simulation.grid().handle_grid_collision(player);
    if (input.shoot)
        player.shoot(aim, input.invulnerable);
    bool decided = false;
    if (++phase_ == 3) {
        phase_ = 0;
        decided = true;
        for (auto &enemy : simulation.get_enemies())
            if (enemy.is_active && !enemy.frozen) {
                enemy.invulnerable = input.invulnerable;
                enemy.tick();
            }
    }
    simulation.update_enemies(1, input.invulnerable);
    simulation.update_objects(1);
    simulation.update_bolts(1);
    simulation.update_arrows(1, input.invulnerable);
    // Clamp rewards from contact kills as well as projectile kills.
    player.health = std::clamp(player.health, 0.f, player.max_health);
    player.mana = std::clamp(player.mana, 0.f, player.max_mana);
    return decided;
}
} // namespace dotio
