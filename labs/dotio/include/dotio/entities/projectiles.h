#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/arrow.h"
#include "dotio/entities/bolt.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <optional>

namespace dotio {
class Crates;
class Grid;

class Projectiles {
  public:
    Projectiles() = default;
    Projectiles(const Projectiles &) = delete;
    Projectiles &operator=(const Projectiles &) = delete;

    Tracker<Arrow> &arrows() { return arrows_.get_tracker(); }
    Tracker<Bolt> &bolts() { return bolts_.get_tracker(); }
    void add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);
    void add_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);

    void record_enemies(Tracker<Enemy> &enemies);
    void shift(kinetra::Vec2 shift);
    void clear();

    std::optional<kinetra::Vec2> update_arrows(float delta, bool invulnerable, bool inert, Player &player,
                                               const Grid &grid, Crates &crates);
    int update_bolts(float delta, bool inert, Tracker<Enemy> &enemies, Player &player, const Grid &grid,
                     Crates &crates);

  private:
    TrackerData<Arrow, 666> arrows_;
    TrackerData<Bolt, 20> bolts_;
    std::array<kinetra::Vec2, 666> previous_enemy_positions_{};
    bool enemies_moved_{};
};
}
