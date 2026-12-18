#include "dotio/frame/tick.h"

#include "dotio/simulation.h"

#include <algorithm>

namespace dotio {
void MovePlayer::run(TickContext &tick) {
    // The dying ticks: the player of a round that is over neither moves nor regenerates.
    if (tick.simulation.round_over())
        return;
    auto &player = tick.simulation.get_player();
    player.heading = tick.input.heading;
    player.speed = 1;
    player.update(1);
}

void StreamWindow::run(TickContext &tick) {
    tick.aim -= tick.simulation.stream_around_player();
}

void ConstrainPlayer::run(TickContext &tick) {
    tick.simulation.grid().handle_grid_collision(tick.simulation.get_player());
}

void ShootBolt::run(TickContext &tick) {
    if (tick.input.shoot && !tick.simulation.round_over())
        tick.simulation.get_player().shoot(tick.aim, tick.input.invulnerable);
}

void Decide::run(TickContext &tick) {
    tick.decided = true;
    tick.simulation.plan_pursuits();
    for (auto &enemy : tick.simulation.get_enemies())
        if (enemy.is_active && !enemy.frozen) {
            enemy.invulnerable = tick.input.invulnerable;
            enemy.tick();
        }
}

void PassEnemies::run(TickContext &tick) {
    tick.simulation.pass_enemies();
}

void MoveEnemies::run(TickContext &tick) {
    tick.simulation.update_enemies(1, tick.input.invulnerable);
}

void MoveCrates::run(TickContext &tick) {
    tick.simulation.update_objects(1);
}

void MoveBolts::run(TickContext &tick) {
    tick.simulation.update_bolts(1);
}

void MoveArrows::run(TickContext &tick) {
    tick.simulation.update_arrows(1, tick.input.invulnerable);
}

void ClampPlayer::run(TickContext &tick) {
    auto &player = tick.simulation.get_player();
    // Clamp rewards from contact kills as well as projectile kills.
    player.health = std::clamp(player.health, 0.f, player.max_health);
    player.mana = std::clamp(player.mana, 0.f, player.max_mana);
    tick.simulation.finish_tick(tick.input.invulnerable);
}
} // namespace dotio
