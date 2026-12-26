#pragma once

#include "dotio/application.h"
#include "dotio/replay.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace dotio {

class Ghost {
  public:
    static constexpr double trail_seconds = 1.5;
    static constexpr std::uint64_t most_frames = 16;

    void start(OpenedReplay replay);
    void clear();
    void follow(Application &live);

    bool running() const { return player_ != nullptr && !stopped_; }
    bool shown() const { return shown_; }
    kinetra::Vec2 position() const { return position_; }
    float radius() const { return radius_; }
    const std::vector<kinetra::Vec2> &bolts() const { return bolts_; }
    const kinetra::Trail &trail() const { return trail_; }
    int kills_ahead() const { return kills_ahead_; }
    float best_seconds() const { return best_seconds_; }

  private:
    struct Sample {
        std::uint64_t tick{};
        std::vector<std::optional<kinetra::Vec2>> places;
    };

    void begin(OpenedReplay replay);
    void hide();
    void run_to(std::uint64_t tick, std::uint64_t frames);
    void sample(std::uint64_t tick, const std::vector<std::optional<kinetra::Vec2>> &moving);
    void place_at(double tick);

    std::unique_ptr<ReplayPlayer> player_;
    std::vector<Sample> samples_;
    std::uint64_t seen_{};
    double shown_tick_{};
    int kills_before_{};
    kinetra::Vec2 position_{};
    float radius_{};
    std::vector<kinetra::Vec2> bolts_;
    kinetra::Trail trail_{trail_seconds};
    int kills_ahead_{};
    float best_seconds_{};
    bool stopped_{};
    bool shown_{};
};

}
