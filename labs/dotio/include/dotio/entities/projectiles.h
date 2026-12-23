#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/arrow.h"
#include "dotio/entities/bolt.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <array>
#include <optional>
#include <vector>

namespace dotio {
class Grid;
class Ally;
class Moments;

struct Fallen {
    kinetra::Vec2 at{};
    bool elite{};
};

struct BoltHits {
    std::vector<Fallen> fallen;
    std::vector<Crates::Broken> broken;
};

class Projectiles {
  public:
    Projectiles() = default;
    Projectiles(const Projectiles &) = delete;
    Projectiles &operator=(const Projectiles &) = delete;

    Tracker<Arrow> &arrows() { return arrows_.get_tracker(); }
    Tracker<Bolt> &bolts() { return bolts_.get_tracker(); }
    const TrackerData<Arrow, 666> &arrow_pool() const { return arrows_; }
    const TrackerData<Bolt, 20> &bolt_pool() const { return bolts_; }
    Tracker<Bolt> &ally_bolts() { return ally_bolts_.get_tracker(); }
    const TrackerData<Bolt, 8> &ally_bolt_pool() const { return ally_bolts_; }
    void add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);
    void add_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);
    void add_ally_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);

    void record_enemies(Tracker<Enemy> &enemies);
    void shift(kinetra::Vec2 shift);
    void clear();

    std::optional<kinetra::Vec2> update_arrows(float delta, bool invulnerable, bool inert, Player &player,
                                               Ally &ally, const Grid &grid, Crates &crates,
                                               Moments &moments);
    BoltHits update_bolts(float delta, bool inert, Tracker<Enemy> &enemies, Player &player, const Grid &grid,
                          Crates &crates, Moments &moments);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    TrackerData<Arrow, 666> arrows_;
    TrackerData<Bolt, 20> bolts_;
    TrackerData<Bolt, 8> ally_bolts_;
    std::array<kinetra::Vec2, 666> previous_enemy_positions_{};
    bool enemies_moved_{};
};
}
