#pragma once

#include "dotio/entities/pickups.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace dotio {
class Enemy;
template <typename T> struct Tracker;

enum class MomentKind {
    player_hit,
    enemy_hit,
    kill,
    touch,
    gift,
    ally_freed,
    ally_fallen,
    cage_closed,
    hunter_called,
    death,
};

struct Moment {
    MomentKind kind{};
    kinetra::Vec2 at{};
    kinetra::Color color{};
    bool hunting{};
    std::size_t slot{};
    std::uint64_t generation{};
    std::size_t hunters_left{};
    GiftKind gift{};
    int portions{1};
    float size{1};
};

[[nodiscard]] bool hunting(const Enemy &enemy);
[[nodiscard]] Moment moment_of(MomentKind kind, const Enemy &enemy, Tracker<Enemy> &enemies);

class Moments {
  public:
    static constexpr std::size_t most = 32;

    void clear() { moments_.clear(); }
    void add(const Moment &moment) {
        if (moments_.size() == most)
            moments_.erase(moments_.begin());
        moments_.push_back(moment);
    }
    void shift(kinetra::Vec2 shift) {
        for (auto &moment : moments_)
            moment.at -= shift;
    }
    std::span<const Moment> all() const { return moments_; }

  private:
    std::vector<Moment> moments_;
};

}
