#pragma once

namespace dotio {
class Weapon {
  public:
    static constexpr int capacity = 10;

    int arrows_fired() const { return arrows_fired_; }
    float cooldown() const { return cooldown_; }
    bool empty() const { return arrows_fired_ >= capacity; }
    bool reloaded() const { return arrows_fired_ <= 1; }
    float used_ratio() const { return static_cast<float>(arrows_fired_) / static_cast<float>(capacity); }

    void fire() { ++arrows_fired_; }
    void reload_two() { arrows_fired_ -= 2; }
    void refill() { arrows_fired_ = 1; }
    void start_cooldown(float seconds) { cooldown_ = seconds; }
    void count_down(float seconds) {
        if (cooldown_ > 0.0f)
            cooldown_ -= seconds;
        if (cooldown_ < 0.0f)
            cooldown_ = 0.0f;
    }

  private:
    int arrows_fired_{1};
    float cooldown_{};
};
}
