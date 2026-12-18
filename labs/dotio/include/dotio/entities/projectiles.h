#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/arrow.h"
#include "dotio/entities/bolt.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <array>
#include <optional>

namespace dotio {
class Crates;
class Grid;

/// The enemies' arrows and the player's bolts in their pools, and what they hit: a wall, a
/// crate, the player or an enemy, and the rewards of a kill. Positions in legacy pixels of
/// the resident window. Not copyable: the pools' trackers point into this object.
class Projectiles {
  public:
    Projectiles() = default;
    Projectiles(const Projectiles &) = delete;
    Projectiles &operator=(const Projectiles &) = delete;

    /// The arrows' pool.
    Tracker<Arrow> &arrows() { return arrows_.get_tracker(); }
    /// The bolts' pool.
    Tracker<Bolt> &bolts() { return bolts_.get_tracker(); }
    /// The arrows' and bolts' pools, read-only.
    const TrackerData<Arrow, 666> &arrow_pool() const { return arrows_; }
    const TrackerData<Bolt, 20> &bolt_pool() const { return bolts_; }
    /// Fills the next arrow slot (see Tracker::add_instance).
    void add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity);
    /// Fills the next bolt slot.
    void add_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity);

    /// Records where every enemy of the pool stands before the enemies move, so the next
    /// update_bolts() sweeps their motion too.
    void record_enemies(Tracker<Enemy> &enemies);
    /// Moves every projectile by `-shift`, as the window moves by `shift`, and forgets the
    /// recorded enemy positions.
    void shift(kinetra::Vec2 shift);
    /// Deactivates every projectile and forgets the recorded enemy positions.
    void clear();

    /// Moves the arrows over `delta` updates and stops each at the first wall, crate or player
    /// hit; a player hit costs 10 health (none when `invulnerable` or `inert`), a crate hit
    /// pushes it. Returns the velocity of the arrow, at once, when its hit left the player without
    /// health and the player is not `inert` (the dying ticks of Simulation::round_over()): the
    /// caller ends the round.
    std::optional<kinetra::Vec2> update_arrows(float delta, bool invulnerable, bool inert, Player &player,
                                               const Grid &grid, Crates &crates);
    /// Moves the bolts over `delta` updates and stops each at the first wall, crate or enemy
    /// hit, sweeping the enemies' own movement since record_enemies(); a lethal hit rewards the
    /// player with health, mana for a recovering or kamikaze enemy, and a kill, none of them
    /// while the player is `inert`. Returns the number of enemies the bolts killed.
    int update_bolts(float delta, bool inert, Tracker<Enemy> &enemies, Player &player, const Grid &grid,
                     Crates &crates);

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    TrackerData<Arrow, 666> arrows_;
    TrackerData<Bolt, 20> bolts_;
    std::array<kinetra::Vec2, 666> previous_enemy_positions_{};
    bool enemies_moved_{};
};
} // namespace dotio
