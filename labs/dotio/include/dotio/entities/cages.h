#pragma once

#include "dotio/entities/pickups.h"
#include "dotio/navigation/cell.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <span>
#include <vector>

namespace dotio {
class Player;

struct Cage {
    math::GridEntry cell;
    kinetra::Vec2 position{};
    bool opened{};
};

class Cages {
  public:
    static constexpr float radius = 38;

    const std::vector<Cage> &all() const { return cages_; }
    const std::vector<math::GridEntry> &opened() const { return opened_; }
    void clear();
    void populate(std::span<const DeadEnd> ends, math::GridEntry corner);
    const Cage *closed_at(const Player &player) const;
    void open(math::GridEntry cell);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Cage> cages_;
    std::vector<math::GridEntry> opened_;
};
}
