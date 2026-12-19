#include "dotio/killcam.h"
#include "dotio/application.h"
#include "dotio/snapshot.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <sstream>
#include <utility>

namespace dotio {

void Killcam::clear() {
    snapshots_.clear();
    frames_.clear();
    frame_count_ = 0;
    recording_ = false;
    start_state_.clear();
    played_.clear();
    next_ = 0;
    window_start_ = death_ = 0;
    clock_ = held_ = 0;
    shown_.reset();
}

void Killcam::before_frame(Application &live) {
    auto &world = live.simulation();
    if (world.reset_count() != resets_) {
        clear();
        resets_ = world.reset_count();
    }
    recording_ = world.round_over() == nullptr;
    if (!recording_)
        return;
    const std::uint64_t tick = live.ticks_total();
    if (snapshots_.empty() || tick >= snapshots_.back().tick + snapshot_ticks) {
        std::ostringstream out;
        store_snapshot(out, live, tick);
        snapshots_.push_back({tick, frame_count_, std::move(out).str()});
    }
    while (snapshots_.size() > 1 && snapshots_[1].tick + window_ticks <= tick)
        snapshots_.pop_front();
    while (!frames_.empty() && frames_.front().number < snapshots_.front().frame)
        frames_.pop_front();
}

void Killcam::after_frame(const Application &live) {
    if (!recording_)
        return;
    const FrameInput &input = live.last_frame();
    recording_ = false;
    if (input.steps == 0 && !frames_.empty() && frames_.back().input.steps == 0 &&
        frames_.back().number >= snapshots_.back().frame) {
        frames_.back().input = input;
        return;
    }
    frames_.push_back({frame_count_++, live.ticks_total() - input.steps, input});
}

std::unique_ptr<Application> Killcam::rewound() const {
    try {
        std::istringstream in(start_state_);
        return restored_snapshot(in);
    } catch (const std::exception &) {
        return nullptr;
    }
}

bool Killcam::start(Application &live) {
    shown_.reset();
    played_.clear();
    if (snapshots_.empty())
        return false;
    death_ = live.ticks_total();
    const std::uint64_t wanted = death_ > window_ticks ? death_ - window_ticks : 0;
    const Snapshot *chosen = &snapshots_.front();
    for (const Snapshot &snapshot : snapshots_)
        if (snapshot.tick <= wanted)
            chosen = &snapshot;
    start_state_ = chosen->state;
    for (const Frame &frame : frames_)
        if (frame.number >= chosen->frame)
            played_.push_back(frame);
    window_start_ = std::max(chosen->tick, wanted);
    auto check = rewound();
    if (!check)
        return false;
    for (const Frame &frame : played_) {
        if (frame.tick != check->ticks_total())
            return false;
        check->run_frame(frame.input);
    }
    if (check->ticks_total() != death_ || check->fingerprint() != live.fingerprint())
        return false;
    begin_window();
    return shown_ != nullptr;
}

void Killcam::run_next(Application &application) {
    application.run_frame(played_[next_].input);
    ++next_;
}

void Killcam::begin_window() {
    shown_ = rewound();
    next_ = 0;
    clock_ = held_ = 0;
    if (!shown_)
        return;
    shown_->time().set_paused(true);
    while (next_ < played_.size() && played_[next_].tick + played_[next_].input.steps <= window_start_)
        run_next(*shown_);
}

void Killcam::advance(double elapsed) {
    if (!shown_ || !(elapsed > 0))
        return;
    if (next_ >= played_.size()) {
        held_ += elapsed;
        if (held_ >= hold_seconds)
            begin_window();
        return;
    }
    clock_ += elapsed;
    const double target = double(window_start_) + clock_ * double(Application::real_time_ups);
    while (next_ < played_.size() && double(played_[next_].tick) < target)
        run_next(*shown_);
}

double Killcam::window_seconds() const {
    return double(death_ - window_start_) / double(Application::real_time_ups);
}

double Killcam::progress() const {
    if (!shown_ || death_ <= window_start_)
        return 0;
    const std::uint64_t tick = std::clamp(shown_->ticks_total(), window_start_, death_);
    return double(tick - window_start_) / double(death_ - window_start_);
}

}
