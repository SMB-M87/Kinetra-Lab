#include "skatepark/riders_by_time.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace skatepark {
namespace {

constexpr double frame_seconds = 1.0 / 60, late_frame = 0.022;
constexpr double warm_up_seconds = 0.5, window_seconds = 2, longest_counted = 0.1;
constexpr std::size_t late_one_in = 5, on_time_one_in = 20;
constexpr double most_of_the_frame = 0.8, helped = 0.85;
constexpr int windows_to_step = 3, most_tries = 2;
constexpr double seconds_before_another_try = 60;

double least_above(std::vector<double> &times, std::size_t tenths) {
    const auto place =
        std::next(times.begin(), static_cast<std::ptrdiff_t>((times.size() - 1) * tenths / 10));
    std::ranges::nth_element(times, place);
    return *place;
}

}

RidersByTime::RidersByTime(std::size_t first, std::size_t most) : most_(most) {
    const std::size_t start = std::min(first, most);
    while (first_ + 1 < look::rider_choices.size() && look::rider_choices[first_ + 1] >= start)
        ++first_;
    at_ = first_;
}

std::size_t RidersByTime::riders_of(std::size_t at) const {
    return std::min(look::rider_choices[at], most_);
}

void RidersByTime::frame(const FrameTook &took) {
    if (rests_)
        return;
    if (!took.counts || !(took.interval > 0)) {
        measure_again();
        return;
    }
    const double counted = std::min(took.interval, longest_counted);
    watched_ += counted;
    if (warm_seconds_ < warm_up_seconds) {
        warm_seconds_ += counted;
        return;
    }
    intervals_.push_back(took.interval);
    works_.push_back(took.work.value_or(std::numeric_limits<double>::infinity()));
    window_seconds_ += counted;
    if (window_seconds_ >= window_seconds)
        judge();
}

void RidersByTime::start_over() {
    tried_ = {};
    if (std::exchange(descends_, false))
        at_ = std::max(came_from_, first_);
    rests_ = false;
    measure_again();
}

void RidersByTime::measure_again() {
    warm_seconds_ = window_seconds_ = 0;
    late_windows_ = roomy_windows_ = 0;
    intervals_.clear();
    works_.clear();
}

void RidersByTime::judge() {
    const auto late = static_cast<std::size_t>(
        std::ranges::count_if(intervals_, [](double interval) { return interval > late_frame; }));
    const bool too_late = late * late_one_in > intervals_.size();
    const bool room = late * on_time_one_in <= intervals_.size() && room_for_more();
    const double median = least_above(intervals_, 5);
    window_seconds_ = 0;
    intervals_.clear();
    works_.clear();
    if (too_late) {
        roomy_windows_ = 0;
        if (++late_windows_ >= windows_to_step)
            fewer(median);
        return;
    }
    late_windows_ = 0;
    descends_ = false;
    roomy_windows_ = room ? roomy_windows_ + 1 : 0;
    if (roomy_windows_ >= windows_to_step)
        more();
}

bool RidersByTime::room_for_more() {
    if (at_ == 0 || riders() == most_)
        return false;
    const double for_each = least_above(works_, 9) / static_cast<double>(riders());
    return for_each * static_cast<double>(riders_of(at_ - 1)) <= most_of_the_frame * frame_seconds;
}

void RidersByTime::more() {
    const auto &[too_much, again] = tried_[at_ - 1];
    if (too_much >= most_tries || (too_much > 0 && watched_ < again))
        return;
    --at_;
    measure_again();
}

void RidersByTime::fewer(double median) {
    late_windows_ = 0;
    if (at_ + 1 < look::rider_choices.size()) {
        if (!std::exchange(descends_, true)) {
            before_ = median;
            came_from_ = at_;
        }
        ++tried_[at_].too_much;
        tried_[at_].again = watched_ + seconds_before_another_try;
        ++at_;
        measure_again();
        return;
    }
    if (std::exchange(descends_, false) && median > helped * before_) {
        at_ = std::max(came_from_, first_);
        rests_ = true;
    }
}

}
