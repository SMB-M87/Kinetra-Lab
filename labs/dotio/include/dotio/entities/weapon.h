#pragma once

#include <kinetra/simulation/state_text.h>

namespace dotio {
/// An enemy's bow: the arrows it fired since its last reload and the cooldown until it may
/// shoot or reload again. A plain value; the enemy's AI states decide when to fire, reload
/// and start a cooldown.
class Weapon {
  public:
    /// Arrows one reload holds.
    static constexpr int capacity = 10;

    /// Arrows fired since the last reload, counted from 1 as the original game did; capacity
    /// means empty.
    int arrows_fired() const { return arrows_fired_; }
    /// Seconds until the next shot or reload step.
    float cooldown() const { return cooldown_; }
    /// Ten arrows fired since the last reload.
    bool empty() const { return arrows_fired_ >= capacity; }
    /// At most one arrow left to reload.
    bool reloaded() const { return arrows_fired_ <= 1; }
    /// Arrows fired since the last reload as a fraction of the capacity.
    float used_ratio() const { return static_cast<float>(arrows_fired_) / static_cast<float>(capacity); }

    /// Counts one arrow fired.
    void fire() { ++arrows_fired_; }
    /// Reloads two arrows.
    void reload_two() { arrows_fired_ -= 2; }
    /// Full again, with one arrow counted as fired.
    void refill() { arrows_fired_ = 1; }
    /// Starts a cooldown of `seconds`.
    void start_cooldown(float seconds) { cooldown_ = seconds; }
    /// Counts the cooldown down by `seconds`, not below zero.
    void count_down(float seconds) {
        if (cooldown_ > 0.0f)
            cooldown_ -= seconds;
        if (cooldown_ < 0.0f)
            cooldown_ = 0.0f;
    }

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    int arrows_fired_{1};
    float cooldown_{};
};
} // namespace dotio
