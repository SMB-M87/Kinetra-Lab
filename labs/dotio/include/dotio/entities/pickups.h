#pragma once

#include "dotio/navigation/cell.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace dotio {
class Grid;
class Moments;
class Player;

namespace gift_color {
inline constexpr kinetra::Color mana{0.25f, 0.55f, 1}, health{0.95f, 0.3f, 0.4f};
}

enum class GiftKind { mana, health };

struct GiftTraits {
    std::string_view name;
    std::string_view taken_text;
    float amount;
    float Player::*value;
    float Player::*most;
    kinetra::Color color;
};
const GiftTraits &traits_of(GiftKind kind);

struct DeadEnd {
    math::GridEntry cell;
    std::optional<GiftKind> gift;
};
std::optional<DeadEnd> dead_end_at(const Grid &grid, std::uint32_t seed, math::GridEntry cell);

struct Gift {
    GiftKind kind{};
    kinetra::Vec2 position{};
    std::optional<math::GridEntry> dead_end{};
    int lasts{};
    int ticks_left{};
};

class Pickups {
  public:
    static constexpr float radius = 23;

    const std::vector<Gift> &all() const { return gifts_; }
    const std::vector<math::GridEntry> &taken() const { return taken_; }
    void clear();
    void add(const Gift &gift) { gifts_.push_back(gift); }
    void populate(const Grid &grid, std::uint32_t seed, math::GridEntry corner);
    void shift(kinetra::Vec2 shift);
    void take(Player &player, Moments &moments);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Gift> gifts_;
    std::vector<math::GridEntry> taken_;
};
}
