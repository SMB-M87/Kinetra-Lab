#pragma once

#include "dotio/navigation/cell.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {
class Crates;
class Grid;
class Moments;
class Player;

namespace gift_color {
inline constexpr kinetra::Color mana{0.25f, 0.55f, 1}, health{0.95f, 0.3f, 0.4f};
}

enum class GiftKind { mana, health };
inline constexpr std::array gift_kinds{GiftKind::mana, GiftKind::health};

struct GiftTraits {
    std::string_view name;
    std::string_view given;
    float amount;
    float Player::*value;
    float Player::*most;
    kinetra::Color color;
};
const GiftTraits &traits_of(GiftKind kind);
std::string taken_text(GiftKind kind, int gifts = 1);
GiftKind draw_gift_kind(std::mt19937 &random);

struct DeadEnd {
    math::GridEntry cell;
    std::optional<GiftKind> gift;
};
std::optional<DeadEnd> dead_end_at(const Grid &grid, std::uint32_t seed, math::GridEntry cell);
std::vector<DeadEnd> dead_ends_of(const Grid &grid, std::uint32_t seed, math::GridEntry corner);

struct Gift {
    GiftKind kind{};
    kinetra::Vec2 position{};
    std::optional<math::GridEntry> dead_end{};
    int lasts{};
    int ticks_left{};
    bool large{};

    bool runs_out() const { return lasts > 0; }
    float share_left() const { return runs_out() ? float(ticks_left) / float(lasts) : 1; }
    int portions() const;
    float radius() const;
};

class Pickups {
  public:
    static constexpr float radius = 23, large_radius = 1.4f * radius;
    static constexpr int large_portions = 2;
    static constexpr int ticks_per_second = 60;
    static constexpr int dropped_ticks = 15 * ticks_per_second;
    static constexpr int aid_wait_ticks = 8 * ticks_per_second;
    static constexpr int aid_pause_ticks = 45 * ticks_per_second;
    static constexpr float aid_mana = 10;
    static constexpr float aid_nearest = 4, aid_farthest = 6;

    const std::vector<Gift> &all() const { return gifts_; }
    const std::vector<math::GridEntry> &taken() const { return taken_; }
    void clear();
    void add(const Gift &gift) { gifts_.push_back(gift); }
    void drop(GiftKind kind, kinetra::Vec2 at, bool large = false);
    void drop_from_kill(kinetra::Vec2 at, float chance, std::mt19937 &random);
    void drop_from_elite(kinetra::Vec2 at, std::mt19937 &random);
    void populate(std::span<const DeadEnd> ends, math::GridEntry corner);
    void shift(kinetra::Vec2 shift);
    void take(Player &player, Moments &moments);
    void run_out();
    void aid(const Player &player, const Grid &grid, const Crates &crates, std::mt19937 &random);
    int low_mana_ticks() const { return low_mana_ticks_; }
    int aid_pause() const { return aid_pause_; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<Gift> gifts_;
    std::vector<math::GridEntry> taken_;
    int low_mana_ticks_{};
    int aid_pause_{};
};
}
