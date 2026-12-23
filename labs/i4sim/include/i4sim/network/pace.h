#pragma once
#include <algorithm>
#include <chrono>
#include <optional>

namespace i4sim::network {
class Pace {
  public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds longest_lag{100};

    explicit Pace(Clock::duration frame) : frame_(frame) {}

    Clock::time_point after_frame(Clock::time_point now, bool runs) {
        due_ = std::max(due_.value_or(now), runs ? now - longest_lag : now);
        if (runs)
            *due_ += frame_;
        return *due_;
    }

  private:
    Clock::duration frame_;
    std::optional<Clock::time_point> due_;
};
}
