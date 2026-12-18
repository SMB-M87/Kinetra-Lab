#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace dotio {
class Grid;

/// The crates of the resident window: dynamic bodies without AI, one per loaded room, that
/// the player, the enemies, the walls and the projectiles push around. Positions in legacy
/// pixels of the window.
class Crates {
  public:
    /// One crate and the absolute cell of its room, which streaming does not change, so a
    /// room that is loaded again gets no second crate.
    struct Crate {
        int row, column;
        kinetra::Body body;
    };

    /// The crates, in the order they were placed.
    const std::vector<Crate> &all() const { return crates_; }
    /// Places a crate in each room of the window whose absolute cell has none yet: rooms lie
    /// 32 cells apart, the crate at cell 18 of each, at least six cells inside the window and
    /// on the floor. `offset_row` and `offset_column` give the window's absolute corner.
    void populate(const Grid &grid, int offset_row, int offset_column);
    /// Moves every crate by `-shift`, as the window moves by `shift`, and drops those within
    /// three cells of its edge.
    void shift(kinetra::Vec2 shift);
    /// Drops the crates `outside` accepts.
    void erase_if(const std::function<bool(const Crate &)> &outside);
    /// Moves the crates over `delta` updates and resolves, in six passes, their contacts with
    /// the player, the active enemies that are not frozen and within 60 pixels, each other and
    /// the walls; the player is pushed out of the walls after each pass.
    void update(float delta, Player &player, Tracker<Enemy> &enemies, const Grid &grid);
    /// The crate `segment` meets first when it is `radius` thicker, as its index and the
    /// fraction along the segment, or nothing.
    std::optional<std::pair<std::size_t, float>> first_hit(kinetra::Segment segment, float radius) const;
    /// Pushes crate `index` by `impulse` at `point`.
    void push(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point);

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Crate> crates_;
};
} // namespace dotio
