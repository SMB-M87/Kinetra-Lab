#pragma once
#include <algorithm>
#include <chrono>
#include <optional>

namespace i4sim::network {
class Pace {
  public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::milliseconds longest_lag{100};

    explicit Pace(Clock::duration tick) : tick_(tick) {}

    Clock::time_point after_frame(Clock::time_point now, bool ticked) {
        due_ = std::max(due_.value_or(now), ticked ? now - longest_lag : now);
        if (ticked)
            *due_ += tick_;
        return *due_;
    }

  private:
    Clock::duration tick_;
    std::optional<Clock::time_point> due_;
};
}
