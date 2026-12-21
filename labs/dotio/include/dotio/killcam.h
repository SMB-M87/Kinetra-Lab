#pragma once

#include "dotio/application.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace dotio {

inline constexpr double killcam_seconds = 5;

class Killcam {
  public:
    static constexpr std::uint64_t snapshot_ticks = Application::real_time_ups;
    static constexpr std::uint64_t window_ticks =
        static_cast<std::uint64_t>(killcam_seconds * Application::real_time_ups);
    static constexpr double hold_seconds = 0.6;

    void clear();
    void before_frame(Application &live);
    void after_frame(const Application &live);
    bool start(Application &live);
    void advance(double elapsed);

    bool ready() const { return shown_ != nullptr; }
    Application *shown() { return shown_.get(); }
    double progress() const;
    double window_seconds() const;
    std::size_t snapshots() const { return snapshots_.size(); }
    std::size_t frames() const { return frames_.size(); }
    std::uint64_t first_tick() const { return window_start_; }
    std::uint64_t last_tick() const { return death_; }

  private:
    struct Snapshot {
        std::uint64_t tick{};
        std::uint64_t frame{};
        std::string state;
    };
    struct Frame {
        std::uint64_t number{};
        std::uint64_t tick{};
        FrameInput input;
    };

    std::deque<Snapshot> snapshots_;
    std::deque<Frame> frames_;
    std::uint64_t frame_count_{};
    std::uint64_t resets_{};
    bool recording_{};

    std::string start_state_;
    std::vector<Frame> played_;
    std::size_t next_{};
    std::uint64_t window_start_{}, death_{};
    double clock_{}, held_{};
    std::unique_ptr<Application> shown_;

    std::unique_ptr<Application> rewound() const;
    void run_next(Application &application);
    void begin_window();
};

}
