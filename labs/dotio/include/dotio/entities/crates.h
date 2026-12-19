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

class Crates {
  public:
    struct Crate {
        int row, column;
        kinetra::Body body;
    };

    const std::vector<Crate> &all() const { return crates_; }
    void populate(const Grid &grid, int offset_row, int offset_column);
    void shift(kinetra::Vec2 shift);
    void erase_if(const std::function<bool(const Crate &)> &outside);
    void update(float delta, Player &player, Tracker<Enemy> &enemies, const Grid &grid);
    std::optional<std::pair<std::size_t, float>> first_hit(kinetra::Segment segment, float radius) const;
    void push(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Crate> crates_;
};
}
