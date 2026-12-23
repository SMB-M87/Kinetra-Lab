#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/progress_windows.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace i4sim {
struct FlowLimits {
    float arrival_distance{10};
    float progress_distance{10};
    double stuck_seconds{10};
    double waiting_window{0.1};
    float waiting_distance{1};
};

class FlowMetrics {
  public:
    explicit FlowMetrics(FlowLimits limits = {});
    void observe(const Simulation &simulation);
    double waiting_by_displacement() const { return windows_.waiting_seconds(); }
    std::uint64_t active_goal_ticks() const { return active_goal_ticks_; }
    const kinetra::ProgressWindows &windows() const { return windows_; }
    std::size_t stuck_movers() const;
    std::size_t stuck_now() const;

  private:
    struct Track {
        kinetra::Vec2 destination;
        float best{};
        std::uint64_t since{};
        bool active{}, stuck{}, ever_stuck{};
    };
    FlowLimits limits_;
    std::vector<Track> tracks_;
    bool started_{};
    std::uint64_t observations_{}, active_goal_ticks_{};
    kinetra::ProgressWindows windows_;
    std::vector<kinetra::ProgressSample> samples_;
};
}
