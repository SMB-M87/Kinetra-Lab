#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/pickups.h"
#include "dotio/entities/player.h"
#include "dotio/navigation/cell.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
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
        std::optional<GiftKind> gift{};
        int hits{};
    };
    struct Broken {
        kinetra::Vec2 at;
        GiftKind gift;
    };
    static constexpr int most_hits = 2;

    const std::vector<Crate> &all() const { return crates_; }
    const std::vector<math::GridEntry> &broken() const { return broken_; }
    void clear();
    void populate(const Grid &grid, std::uint32_t seed, math::GridEntry corner);
    void mend(const Grid &grid, std::uint32_t seed, math::GridEntry corner);
    void shift(kinetra::Vec2 shift);
    void erase_if(const std::function<bool(const Crate &)> &outside);
    void update(float delta, Player &player, Tracker<Enemy> &enemies, const Grid &grid);
    std::optional<std::pair<std::size_t, float>> first_hit(kinetra::Segment segment, float radius,
                                                           bool passes_start = false) const;
    void push(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point);
    std::optional<Broken> strike(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Crate> crates_;
    std::vector<math::GridEntry> broken_;
};
std::optional<GiftKind> crate_gift(std::uint32_t seed, math::GridEntry cell);
}
